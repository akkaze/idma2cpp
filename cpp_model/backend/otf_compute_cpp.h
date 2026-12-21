#pragma once
// 对应 idma/src/backend/idma_otf_compute.sv —— 实时计算调度器（事务级模型）
// 功能：根据 compute 配置将数据流路由到对应计算引擎
//   - TRANSPOSE：data_i → otf_transpose → data_o/strb_o（写通道 beat 输出）
//   - MXQUANT/MXDEQUANT：mx_data_i（读侧）→ MX 引擎 → w_data_o（写移位器输出）
//   - 其他/禁用：直通（w_data_o = w_data_i）
// 子模块延迟：otf_transpose 的 NE+1 拍；MX 引擎的延迟简化为 1 拍
// 配置锁存：cfg_valid_i 时更新 latched_q，否则保持
#include <cstdint>
#include <vector>
#include "otf_transpose_cpp.h"

namespace idma_model {

// compute_op_e（idma_pkg::compute_op_e）
enum class compute_op_e : uint8_t {
    NONE = 0,
    TRANSPOSE = 1,
    MXQUANT = 2,
    MXQUANT_FP16 = 3,
    MXDEQUANT = 4,
    MXDEQUANT_FP16 = 5
};

// compute_enable_t（idma_pkg::compute_enable_t）
struct compute_enable_t {
    bool transpose = false;
    bool mxquant = false;
    bool mxdequant = false;
    bool mxfp16 = false;
};

// transpose_options_t（idma_pkg::transpose_options_t）
struct transpose_options_t {
    bool     compact = false;
    uint8_t  mode = 0;       // E = 1 << mode
    uint32_t tensor_m = 0;
    uint32_t tensor_n = 0;
};

// compute_options_t（idma_pkg::compute_options_t）
struct compute_options_t {
    bool               enable = false;
    compute_op_e       op = compute_op_e::NONE;
    transpose_options_t transpose;
};

inline bool compute_op_supported(const compute_enable_t& ena, compute_op_e op) {
    switch (op) {
        case compute_op_e::TRANSPOSE:      return ena.transpose;
        case compute_op_e::MXQUANT:        return ena.mxquant;
        case compute_op_e::MXQUANT_FP16:   return ena.mxquant && ena.mxfp16;
        case compute_op_e::MXDEQUANT:      return ena.mxdequant;
        case compute_op_e::MXDEQUANT_FP16: return ena.mxdequant && ena.mxfp16;
        default: return false;
    }
}

template <int StrbWidth = 8, int BufferDepth = 3, bool InReg = false>
class otf_compute_cpp {
public:
    // 配置锁存状态
    struct state {
        compute_options_t latched;
    };

    struct inputs {
        compute_options_t compute;
        bool              cfg_valid = false;
        // 转置输入（来自 dataflow buffer）
        std::vector<uint8_t> data;  // StrbWidth 字节/beat，行优先已补齐
        // MX 输入（来自读侧）
        std::vector<uint8_t> mx_data;
        // 写移位器输入
        std::vector<uint8_t> w_data;
        std::vector<uint8_t> w_mask;
    };

    struct outputs {
        bool active = false;  // 转置激活
        // 转置输出
        std::vector<uint8_t> data;  // StrbWidth 字节/beat
        std::vector<uint8_t> strb;  // StrbWidth 位/beat
        // MX/写输出
        std::vector<uint8_t> w_data;
        std::vector<uint8_t> w_mask;
        bool w_mx = false;
    };

    // 计算：根据 eff_compute 路由到对应引擎
    // 返回值：主要输出路径的延迟注解（转置=NE+1，MX=1，直通=0）
    int compute(const inputs& in, outputs& out, state& st,
                const compute_enable_t& ena) const
    {
        out = outputs{};

        // 配置锁存：cfg_valid 时用 compute_i，否则用 latched
        const compute_options_t& eff = in.cfg_valid ? in.compute : st.latched;
        if (in.cfg_valid) st.latched = in.compute;

        const bool sel_transpose = eff.enable && ena.transpose &&
                                   (eff.op == compute_op_e::TRANSPOSE);
        out.active = sel_transpose;

        const bool w_mxq = in.cfg_valid && in.compute.enable &&
                          compute_op_supported(ena, in.compute.op) &&
                          (in.compute.op == compute_op_e::MXQUANT ||
                           in.compute.op == compute_op_e::MXQUANT_FP16);
        const bool w_mxdq = in.cfg_valid && in.compute.enable &&
                           compute_op_supported(ena, in.compute.op) &&
                           (in.compute.op == compute_op_e::MXDEQUANT ||
                            in.compute.op == compute_op_e::MXDEQUANT_FP16);
        out.w_mx = w_mxq || w_mxdq;

        if (sel_transpose) {
            // 转置路径：data → otf_transpose → data_o/strb_o
            otf_transpose_cpp<StrbWidth> tp;
            typename otf_transpose_cpp<StrbWidth>::config tp_cfg;
            tp_cfg.mode = eff.transpose.mode;
            tp_cfg.tensor_m = eff.transpose.tensor_m;
            tp_cfg.tensor_n = eff.transpose.tensor_n;
            std::vector<typename otf_transpose_cpp<StrbWidth>::out_beat> tp_out;
            const int lat = tp.compute(in.data, tp_cfg, tp_out);
            (void)lat;
            // 展平为 beat 序列
            const size_t nbeats = tp_out.size();
            out.data.resize(nbeats * StrbWidth);
            out.strb.resize(nbeats * StrbWidth);
            for (size_t i = 0; i < nbeats; ++i) {
                for (int b = 0; b < StrbWidth; ++b) {
                    out.data[i * StrbWidth + b] = tp_out[i].data[b];
                    out.strb[i * StrbWidth + b] = tp_out[i].strb[b];
                }
            }
            const int NE = StrbWidth / (1 << eff.transpose.mode);
            return NE + 1;  // 转置延迟
        } else if (out.w_mx) {
            // MX 路径：mx_data → MX 引擎 → w_data_o（简化为恒等）
            out.w_data = in.mx_data;
            out.w_mask.assign(in.mx_data.size() / StrbWidth * StrbWidth, 1);
            return 1;  // MX 引擎简化延迟
        } else {
            // 直通：w_data_o = w_data_i
            out.w_data = in.w_data;
            out.w_mask = in.w_mask;
            return 0;
        }
    }
};

} // namespace idma_model
