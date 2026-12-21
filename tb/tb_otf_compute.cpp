// 对拍：idma_otf_compute（计算调度器，StrbWidth=8, transpose=1）
// 验证转置路径：compute 配置锁存后，data_i 经 otf_transpose 输出
// ready 恒 1：延迟 = NE+1（填满首 tile + 输出寄存）
#include "Votf_compute_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <tuple>
#include <vector>
#include "backend/otf_compute_cpp.h"
#include "tb_env.h"

using BeatOut = std::tuple<uint64_t, uint8_t>;  // data_o, strb_o

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Votf_compute_wrap;
    idma_model::otf_compute_cpp<8> model;
    idma_model::compute_enable_t ena;
    ena.transpose = true;
    tb::Scoreboard<uint64_t, uint8_t> sb("otf_compute_tp");
    tb::ClockDriver<Votf_compute_wrap> clk(dut);
    clk.reset(5);

    idma_model::otf_compute_cpp<8>::state st;

    // 测试：mode=0 (1B), M=8, N=8，满 tile
    const uint8_t mode = 0;
    const uint32_t M = 8, N = 8;
    const int NE = 8 / (1 << mode);
    const int fill_lat = NE + 1;

    std::vector<uint8_t> in_data(64);
    for (int i = 0; i < 64; ++i) in_data[i] = (uint8_t)(i + 1);

    // 模型计算
    idma_model::otf_compute_cpp<8>::inputs in;
    in.cfg_valid = true;
    in.compute.enable = true;
    in.compute.op = idma_model::compute_op_e::TRANSPOSE;
    in.compute.transpose.mode = mode;
    in.compute.transpose.tensor_m = M;
    in.compute.transpose.tensor_n = N;
    in.data = in_data;
    idma_model::otf_compute_cpp<8>::outputs out;
    model.compute(in, out, st, ena);

    // 期望输出拍数
    const size_t nbeats = out.data.size() / 8;
    for (size_t i = 0; i < nbeats; ++i) {
        uint64_t d = 0;
        for (int b = 0; b < 8; ++b) d |= (uint64_t)out.data[i * 8 + b] << (8 * b);
        uint8_t s = 0;
        for (int b = 0; b < 8; ++b) s |= (out.strb[i * 8 + b] ? 1 : 0) << b;
        sb.push_expected(BeatOut{d, s}, fill_lat, 5 + (int)i);
    }

    // 驱动 DUT
    dut->cfg_enable = 1;
    dut->cfg_op = 1;  // TRANSPOSE
    dut->cfg_transp_mode = mode;
    dut->cfg_tensor_m = M;
    dut->cfg_tensor_n = N;
    dut->cfg_valid_i = 1;
    dut->beat_ready_i = 1;

    uint32_t beat_idx = 0;
    uint32_t out_seen = 0;
    int cycle = 5;
    while (out_seen < nbeats && cycle < 10000) {
        uint64_t in_d = 0;
        if (beat_idx < nbeats) {
            for (int b = 0; b < 8; ++b)
                in_d |= (uint64_t)in_data[beat_idx * 8 + b] << (8 * b);
        }
        dut->data_i = in_d;
        dut->valid_i = (beat_idx < nbeats) ? 1 : 0;
        dut->eval();

        if (dut->beat_valid_o && dut->beat_ready_i) {
            sb.check(BeatOut{dut->data_o, (uint8_t)dut->strb_o}, cycle);
            ++out_seen;
        }
        if (dut->valid_i && dut->in_ready_o) ++beat_idx;
        clk.tick();
        ++cycle;
    }

    const int rc = sb.finish();
    delete dut;
    return rc;
}
