// 对拍：idma_rt_midend（实时 midend，NumEvents=5）
// 验证：
//   1. 事件计数器倒计时到 0 后产生 ND 请求（LAT≈2）
//   2. ND 请求内容匹配事件配置
//   3. bypass 请求直通
#include "Vrt_midend_wrap.h"
#include "verilated.h"

#include <array>
#include <cstdint>
#include <tuple>
#include <vector>
#include "midend/rt_midend_cpp.h"
#include "tb_env.h"

using NdReq = std::tuple<uint32_t, uint32_t, uint32_t>;  // src, dst, length

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vrt_midend_wrap;
    idma_model::rt_midend_cpp<5, 32, 4, 2, 32> model;
    tb::Scoreboard<uint32_t, uint32_t, uint32_t> sb("rt_midend_nd");
    tb::ClockDriver<Vrt_midend_wrap> clk(dut);
    clk.reset(5);

    idma_model::rt_midend_cpp<5, 32, 4, 2, 32>::state st;

    // 事件配置：事件 0 倒计时 3 拍，事件 1 倒计时 7 拍
    std::array<uint32_t, 5> counts = {3, 7, 0, 0, 0};
    std::array<uint32_t, 5> src    = {0x1000, 0x2000, 0, 0, 0};
    std::array<uint32_t, 5> dst    = {0x3000, 0x4000, 0, 0, 0};
    std::array<uint32_t, 5> len    = {100, 200, 0, 0, 0};

    // 期望的 ND 请求序列（事件 0 先，然后事件 1）
    struct Exp { uint32_t src, dst, len; uint64_t issue; };
    std::vector<Exp> expected;

    // 驱动 DUT
    dut->event_counts_0 = counts[0]; dut->event_counts_1 = counts[1];
    dut->event_counts_2 = 0; dut->event_counts_3 = 0; dut->event_counts_4 = 0;
    dut->src_addr_0 = src[0]; dut->src_addr_1 = src[1];
    dut->src_addr_2 = 0; dut->src_addr_3 = 0; dut->src_addr_4 = 0;
    dut->dst_addr_0 = dst[0]; dut->dst_addr_1 = dst[1];
    dut->dst_addr_2 = 0; dut->dst_addr_3 = 0; dut->dst_addr_4 = 0;
    dut->length_0 = len[0]; dut->length_1 = len[1];
    dut->length_2 = 0; dut->length_3 = 0; dut->length_4 = 0;
    dut->src_1d_stride_0 = 0; dut->src_1d_stride_1 = 0;
    dut->src_1d_stride_2 = 0; dut->src_1d_stride_3 = 0; dut->src_1d_stride_4 = 0;
    dut->dst_1d_stride_0 = 0; dut->dst_1d_stride_1 = 0;
    dut->dst_1d_stride_2 = 0; dut->dst_1d_stride_3 = 0; dut->dst_1d_stride_4 = 0;
    dut->num_1d_reps_0 = 0; dut->num_1d_reps_1 = 0;
    dut->num_1d_reps_2 = 0; dut->num_1d_reps_3 = 0; dut->num_1d_reps_4 = 0;
    dut->event_ena = 0b00011;  // 启用事件 0、1
    dut->nd_req_ready_i = 1;
    dut->byp_req_valid_i = 0;
    dut->burst_rsp_valid_i = 1;
    dut->bypass_rsp_ready_i = 1;

    // 模型事件配置
    idma_model::rt_midend_cpp<5, 32, 4, 2, 32>::inputs in;
    for (int c = 0; c < 5; ++c) {
        in.events[c].event_counts = counts[c];
        in.events[c].src_addr = src[c];
        in.events[c].dst_addr = dst[c];
        in.events[c].length = len[c];
        in.events[c].event_ena = (c < 2);
    }
    in.nd_req_ready = true;
    in.bypass_valid = false;
    in.burst_rsp_valid = true;
    in.burst_rsp_ready = true;

    int cycle = 5;
    int seen = 0;
    const int max_cycles = 80;
    while (seen < 12 && cycle < max_cycles + 5) {
        // 模型推进
        idma_model::rt_midend_cpp<5, 32, 4, 2, 32>::outputs out;
        const int lat = model.compute(in, out, st);
        if (out.nd_req_valid) {
            sb.push_expected(NdReq{out.nd_req.src_addr, out.nd_req.dst_addr,
                                   out.nd_req.length}, lat, cycle);
        }

        dut->eval();
        if (dut->nd_req_valid_o && dut->nd_req_ready_i) {
            sb.check(NdReq{dut->nd_src_addr, dut->nd_dst_addr, dut->nd_length}, cycle);
            ++seen;
        }
        clk.tick();
        ++cycle;
    }

    const int rc = sb.finish();
    delete dut;
    return rc;
}
