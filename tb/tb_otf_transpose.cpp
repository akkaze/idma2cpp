// 对拍：idma_otf_transpose（矩阵转置，StrbWidth=8, FullDuplex=1）
// 输入行优先矩阵（按 tile 补齐），输出转置后的 beat 序列 + strb 掩码
// ready 恒 1：每拍输入一拍输出 ⇒ 逐笔延迟注解 = idx（流式位置）
#include "Votf_transpose_wrap.h"
#include "verilated.h"

#include <array>
#include <cstdint>
#include <tuple>
#include <vector>
#include "backend/otf_transpose_cpp.h"
#include "tb_env.h"

using BeatOut = std::tuple<uint64_t, uint8_t>;  // data_o, strb_o

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Votf_transpose_wrap;
    idma_model::otf_transpose_cpp<8, 12, true> model;
    tb::Scoreboard<uint64_t, uint8_t> sb("otf_transpose");
    tb::ClockDriver<Votf_transpose_wrap> clk(dut);
    clk.reset(5);

    // 测试用例：(mode, M, N, 输入字节序列)
    struct Case {
        uint8_t mode;
        uint32_t M, N;
        std::vector<uint8_t> data;
    };

    std::vector<Case> cases;

    // Case 1: mode=0 (1B), M=8, N=8，满 tile
    {
        Case c; c.mode = 0; c.M = 8; c.N = 8;
        c.data.resize(64);
        for (int i = 0; i < 64; ++i) c.data[i] = (uint8_t)(i + 1);
        cases.push_back(c);
    }

    // Case 2: mode=1 (2B), M=4, N=4，满 tile
    {
        Case c; c.mode = 1; c.M = 4; c.N = 4;
        c.data.resize(32);
        for (int i = 0; i < 32; ++i) c.data[i] = (uint8_t)(i + 0x10);
        cases.push_back(c);
    }

    // Case 3: mode=0 (1B), M=5, N=3，边缘 tile（补齐到 8x8）
    {
        Case c; c.mode = 0; c.M = 5; c.N = 3;
        // 补齐到 NE=8 的 tile：y_tiles=1, n_tiles=1
        // 输入按行优先：每行 8 字节（补齐），共 8 行 = 64 字节
        c.data.assign(64, 0);
        for (uint32_t r = 0; r < c.M; ++r)
            for (uint32_t col = 0; col < c.N; ++col)
                c.data[r * 8 + col] = (uint8_t)(r * 10 + col + 1);
        cases.push_back(c);
    }

    int cycle = 5;
    for (const auto& cs : cases) {
        // 模型生成期望输出
        idma_model::otf_transpose_cpp<8, 12, true>::config cfg;
        cfg.mode = cs.mode;
        cfg.tensor_m = cs.M;
        cfg.tensor_n = cs.N;
        std::vector<idma_model::otf_transpose_cpp<8, 12, true>::out_beat> expected;
        model.compute(cs.data, cfg, expected);

        // 延迟模型：FullDuplex=1 时，首拍输出需 NE 拍填满首 tile + 1 拍输出寄存
        //   输出 beat idx 出现在输入 beat idx 之后 NE+1 拍
        const int NE = 8 / (1 << cs.mode);
        const int fill_lat = NE + 1;
        for (const auto& b : expected) {
            uint64_t d = 0;
            for (int i = 0; i < 8; ++i) d |= (uint64_t)b.data[i] << (8 * i);
            uint8_t s = 0;
            for (int i = 0; i < 8; ++i) s |= (b.strb[i] ? 1 : 0) << i;
            // issue = 对应输入 beat 的拍号，lat = NE+1（填满+输出寄存）
            sb.push_expected(BeatOut{d, s}, fill_lat, cycle + b.idx);
        }

        // 驱动 DUT：逐拍输入
        const uint32_t n_tiles = (cs.N + NE - 1) / NE;
        const uint32_t y_tiles = (cs.M + NE - 1) / NE;
        const uint32_t total_beats = n_tiles * y_tiles * NE;

        dut->transp_mode_i = cs.mode;
        dut->tensor_size_m_i = cs.M;
        dut->tensor_size_n_i = cs.N;
        dut->clear_i = 0;
        dut->ready_i = 1;

        uint32_t beat_idx = 0;
        uint32_t out_seen = 0;
        while (out_seen < expected.size() && cycle < 10000) {
            // 输入 beat：按填充顺序 nt 外、rt 内
            uint64_t in_d = 0;
            if (beat_idx < total_beats) {
                const uint32_t tile_idx = beat_idx / NE;
                const uint32_t r = beat_idx % NE;
                const uint32_t nt = tile_idx / y_tiles;
                const uint32_t rt = tile_idx % y_tiles;
                for (int e = 0; e < NE; ++e) {
                    const uint32_t src_row = rt * NE + r;
                    const uint32_t src_col = nt * NE + e;
                    const uint32_t src_byte = (src_row * cs.N + src_col) * (1 << cs.mode);
                    for (int b = 0; b < (1 << cs.mode); ++b) {
                        const int out_byte = e * (1 << cs.mode) + b;
                        if (out_byte < 8 && src_byte + b < cs.data.size())
                            in_d |= (uint64_t)cs.data[src_byte + b] << (8 * out_byte);
                    }
                }
            }
            dut->data_i = in_d;
            dut->valid_i = (beat_idx < total_beats) ? 1 : 0;
            dut->eval();

            if (dut->valid_o && dut->ready_i) {
                sb.check(BeatOut{dut->data_o, (uint8_t)dut->strb_o}, cycle);
                ++out_seen;
            }
            if (dut->valid_i && dut->ready_o) ++beat_idx;
            clk.tick();
            ++cycle;
        }
    }

    const int rc = sb.finish();
    delete dut;
    return rc;
}
