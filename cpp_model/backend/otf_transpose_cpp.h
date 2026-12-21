#pragma once
// 对应 idma/src/backend/idma_otf_transpose.sv —— 实时矩阵转置引擎（事务级模型）
// 功能：将行优先输入的矩阵按 tile 转置输出，边缘 tile 用 strb 掩码
//   元素大小 E = 1 << mode（1/2/4/8 字节），tile 边长 NE = StrbWidth / E
//   填充顺序：col-tile 外、row-tile 内；每 tile 逐行写入 NE 拍
//   输出顺序：与填充同序，每 tile 按列读出 NE 拍（即转置）
// 延迟：FullDuplex=1 时两 bank 乒乓，吞吐 1 beat/cycle；首拍延迟 = NE（填满首 tile）
//   整批输出位置由 out_beat.idx 携带
#include <cstdint>
#include <vector>

namespace idma_model {

template <int StrbWidth = 8, int DimWidth = 12, bool FullDuplex = true>
class otf_transpose_cpp {
public:
    static_assert(StrbWidth >= 2 && (StrbWidth & (StrbWidth - 1)) == 0,
                  "StrbWidth must be a power of two >= 2");
    static constexpr int LaneW = 0;  // computed at runtime via lane_w()

    struct config {
        uint8_t  mode;       // 元素大小: 0->1B, 1->2B, 2->4B, 3->8B
        uint32_t tensor_m;   // 矩阵行数（元素数）
        uint32_t tensor_n;   // 矩阵列数（元素数）
    };

    struct out_beat {
        std::array<uint8_t, StrbWidth> data;
        std::array<uint8_t, StrbWidth> strb;  // 每字节有效位
        int idx;  // 流式位置（延迟注解 = idx）
    };

    // 转置：in 为行优先字节流（已按 tile 补齐），返回转置后的 beat 序列
    // 返回值 = 最后一笔的流式位置（= 输出拍数 - 1）
    int compute(const std::vector<uint8_t>& in, const config& cfg,
                std::vector<out_beat>& out) const
    {
        out.clear();
        const int lw = lane_w();
        const int eff_mode = (cfg.mode > lw) ? lw : cfg.mode;
        const int E = 1 << eff_mode;            // 元素字节数
        const int NE = StrbWidth / E;           // tile 边长（元素数）
        const int log2_ne = lw - eff_mode;
        const uint32_t ne_m1 = NE - 1;

        const uint32_t M = cfg.tensor_m;
        const uint32_t N = cfg.tensor_n;
        const uint32_t y_tiles = (M + ne_m1) >> log2_ne;  // ceil(M/NE)
        const uint32_t n_tiles = (N + ne_m1) >> log2_ne;  // ceil(N/NE)
        const uint32_t leftover_rows = M & ne_m1;
        const uint32_t leftover_cols = N & ne_m1;

        // 输入 beat 总数 = n_tiles * y_tiles * NE
        const uint32_t total_in_beats = n_tiles * y_tiles * NE;

        // 按填充顺序遍历 tile：nt 外、rt 内
        for (uint32_t nt = 0; nt < n_tiles; ++nt) {
            const bool last_n_tile = (nt == n_tiles - 1);
            const uint32_t cols = last_n_tile ? leftover_cols : 0;  // 0 = 全有效
            for (uint32_t rt = 0; rt < y_tiles; ++rt) {
                const bool last_y_tile = (rt == y_tiles - 1);
                const uint32_t rows = last_y_tile ? leftover_rows : 0;

                // 读取该 tile 的 NE 行输入 beat
                // 输入 beat 索引 = nt * y_tiles * NE + rt * NE + r
                for (int r = 0; r < NE; ++r) {
                    out_beat ob{};
                    // 输出 beat r = 原 tile 的第 r 行（即转置后的第 r 列）
                    for (int e = 0; e < NE; ++e) {
                        // 原 tile[e][r] = 原矩阵[rt*NE+e][nt*NE+r]
                        const uint32_t src_row = rt * NE + e;
                        const uint32_t src_col = nt * NE + r;
                        const uint32_t src_byte = (src_row * N + src_col) * E;
                        // 拷贝 E 字节到输出 beat 的第 e 个元素位置
                        for (int b = 0; b < E; ++b) {
                            const int out_byte = e * E + b;
                            if (out_byte < StrbWidth && src_byte + b < in.size()) {
                                ob.data[out_byte] = in[src_byte + b];
                            }
                        }
                    }
                    // strb：元素 e 有效当且仅当 (rows==0 || e<rows) && (cols==0 || r<cols)
                    for (int e = 0; e < NE; ++e) {
                        const bool em = (rows == 0 || e < rows) &&
                                        (cols == 0 || (uint32_t)r < cols);
                        for (int b = 0; b < E; ++b) {
                            const int out_byte = e * E + b;
                            if (out_byte < StrbWidth)
                                ob.strb[out_byte] = em ? 1 : 0;
                        }
                    }
                    ob.idx = static_cast<int>(out.size());
                    out.push_back(std::move(ob));
                }
            }
        }
        return static_cast<int>(out.size()) - 1;
    }

private:
    static constexpr int lane_w() {
        int w = 0;
        for (int s = StrbWidth; s > 1; s >>= 1) ++w;
        return w;
    }
};

} // namespace idma_model
