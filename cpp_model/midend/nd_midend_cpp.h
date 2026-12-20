#pragma once
// 对应 idma/src/midend/idma_nd_midend.sv —— N 维传输分解（事务级模型）
// 功能 = ND 描述符 → 1D burst 流：d_req[0] 为最内层维度，逐维按 reps 循环、
//   按步进维度切换 strides（地址为累加寄存器，语义见 compute 内注释）
// 分解输出是流式的：ready 恒 1 时第 k 个 burst 在请求后第 k 拍可见 ⇒ 逐笔延迟注解 = k
// 全零传输（所有维度 reps==0）：不进 backend，直接回 ND_MIDEND 错误响应（LAT=0）
#include <array>
#include <cstdint>
#include <vector>

namespace idma_model {

// 错误类型（idma_pkg::err_type_e）
inline constexpr uint8_t ERR_ND_MIDEND = 3;

template <int NumDim = 3, int AddrWidth = 32>
class nd_midend_cpp {
public:
    static_assert(NumDim >= 2, "NumDim has to be >= 2");
    static constexpr int LAT = 0;  // 分解组合于请求；流式位置延迟见 per-burst 注解

    struct dim_req {
        uint64_t reps         = 0;  // 本维重复次数（RepWidths=32）
        uint64_t src_strides  = 0;
        uint64_t dst_strides  = 0;
        uint64_t scale_strides = 0;
    };
    struct nd_request {
        uint64_t src_addr   = 0;
        uint64_t dst_addr   = 0;
        uint64_t scale_addr = 0;
        uint64_t length     = 0;
        std::array<dim_req, NumDim - 1> dims{};
    };
    struct burst {
        uint64_t src_addr;
        uint64_t dst_addr;
        uint64_t scale_addr;
        uint64_t length;
        bool     last;  // opt.last：本 ND 传输的最后一笔
        int      idx;   // 流式位置（延迟注解 = idx）
    };

    // 分解：1D burst 列表写入 out（顺序 = RTL 发射顺序）
    // 返回值 = 延迟注解：ready 恒 1 时整批发射占 N 拍，最后一笔在请求后第 N-1 拍可见
    //   （每笔 burst 的流式位置由 idx 字段携带）；全零传输返回 0（错误响应同拍）
    // 地址推进精确复刻 RTL：地址累加寄存器 + stride_sel_q（上一拍 stage_clear 的
    //   popcount）选择步进维度，stride_sel_q==NumDim-1 时复位回基址；
    //   计数器 clear/en 按 stage_done 链求与，reps==0 的维被 stage_zero 旁路
    int compute(const nd_request& nd, std::vector<burst>& out) const
    {
        out.clear();
        bool all_zero = true;
        for (const auto& d : nd.dims) {
            if (d.reps != 0) all_zero = false;
        }
        if (all_zero) {  // zero transfer：由 zero_response() 生成错误响应
            return 0;
        }

        // RTL 状态（FFL/FF 复位值）
        std::array<uint64_t, NumDim - 1> counters{};
        counters.fill(1);                       // idma_nd_counter 复位为 1
        int  stride_sel_q  = NumDim - 1;        // FFL 复位值
        bool burst_sent_q  = false;             // FF 复位值
        uint64_t src_q = 0, dst_q = 0, scale_q = 0;  // FFL 复位 '0

        // stage_done（组合于 counter_q）：复位后的首拍值
        std::array<bool, NumDim> done{};
        done[0] = true;
        for (int d = 0; d < NumDim - 1; ++d) {
            done[d + 1] = (nd.dims[d].reps == 0) ? true : (counters[d] == nd.dims[d].reps);
            // reps==0 时为链式旁路，此处链上更低维尚未算完，先按自身 done 语义近似；
            // 精确链式值在每拍边沿重算（见下方 done_next）
        }
        // 首拍精确化（升序依赖）
        for (int d = 0; d < NumDim - 1; ++d) {
            if (nd.dims[d].reps == 0) {
                bool chain = true;
                for (int j = 0; j <= d; ++j) chain = chain && done[j];
                done[d + 1] = chain;
            }
        }
        std::array<bool, NumDim - 1> clear{};

        for (;;) {
            // 组合发射（burst_req_o 组合于状态与 nd_req_i）
            auto calc = [&](uint64_t q, uint64_t base,
                            const std::array<uint64_t, NumDim - 1>& strides) {
                if (stride_sel_q == NumDim - 1) return base;
                return burst_sent_q ? q + strides[stride_sel_q] : q;
            };
            const uint64_t src   = calc(src_q,   nd.src_addr,   gather(nd.dims, 1));
            const uint64_t dst   = calc(dst_q,   nd.dst_addr,   gather(nd.dims, 2));
            const uint64_t scale = calc(scale_q, nd.scale_addr, gather(nd.dims, 3));
            bool last = true;  // &(stage_done[NumDim-1:0])
            for (int d = 0; d < NumDim; ++d) last = last && done[d];
            out.push_back(burst{src, dst, scale, nd.length, last,
                                static_cast<int>(out.size())});
            if (last) break;

            // 边沿（adv = burst_req_ready = 1）
            // 1) clear/en 由本拍 stage_done 组合
            std::array<bool, NumDim - 1> en{};
            for (int d = 0; d < NumDim - 1; ++d) {
                bool chain = true;  // &(done[d:0])
                for (int j = 0; j <= d; ++j) chain = chain && done[j];
                en[d] = chain;
                clear[d] = done[d + 1] && chain;  // &(done[d+1:0])
            }
            // 2) 计数器更新
            std::array<uint64_t, NumDim - 1> counters_next{};
            for (int d = 0; d < NumDim - 1; ++d) {
                counters_next[d] = clear[d] ? 1 : (en[d] ? counters[d] + 1 : counters[d]);
            }
            // 3) stage_done 更新（下一拍值：组合于更新后的 counter_q；旁路维链式透传）
            std::array<bool, NumDim> done_next{};
            done_next[0] = true;
            for (int d = 0; d < NumDim - 1; ++d) {
                if (nd.dims[d].reps == 0) {
                    bool chain = true;
                    for (int j = 0; j <= d; ++j) chain = chain && done_next[j];
                    done_next[d + 1] = chain;
                } else {
                    done_next[d + 1] = (counters_next[d] == nd.dims[d].reps);
                }
            }
            // 4) 地址累加寄存器与 stride_sel 推进（本拍组合值）
            int stride_sel_d = 0;
            for (int d = 0; d < NumDim - 1; ++d) stride_sel_d += clear[d] ? 1 : 0;
            src_q   = calc(src_q,   nd.src_addr,   gather(nd.dims, 1));
            dst_q   = calc(dst_q,   nd.dst_addr,   gather(nd.dims, 2));
            scale_q = calc(scale_q, nd.scale_addr, gather(nd.dims, 3));
            stride_sel_q = stride_sel_d;
            burst_sent_q = true;
            counters = counters_next;
            done = done_next;
        }
        return static_cast<int>(out.size()) - 1;  // 最后一笔的流式位置
    }

    // 提取各维 stride（which：1=src、2=dst、3=scale）
    static std::array<uint64_t, NumDim - 1> gather(const std::array<dim_req, NumDim - 1>& dims,
                                                   int which)
    {
        std::array<uint64_t, NumDim - 1> s{};
        for (int d = 0; d < NumDim - 1; ++d) {
            s[d] = which == 1 ? dims[d].src_strides
                 : which == 2 ? dims[d].dst_strides
                              : dims[d].scale_strides;
        }
        return s;
    }

    // 全零传输的错误响应（组合生成，LAT=0）
    struct zero_rsp {
        bool    valid;
        uint8_t error;
        uint8_t err_type;
    };
    static zero_rsp zero_response(const nd_request& nd)
    {
        bool all_zero = true;
        for (const auto& d : nd.dims) {
            if (d.reps != 0) all_zero = false;
        }
        if (!all_zero) return {false, 0, 0};
        return {true, 1, ERR_ND_MIDEND};
    }
};

} // namespace idma_model
