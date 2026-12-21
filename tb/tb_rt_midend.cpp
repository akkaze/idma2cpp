// 对拍：idma_rt_midend（实时 midend，NumEvents=5）
// 验证：
//   1. 事件计数器倒计时到 0 后产生 ND 请求（事件溢出当拍组合可见，LAT=0）
//   2. ND 请求内容匹配事件配置
//   3. 每笔请求按 Scoreboard 契约核对功能与 latency
#include "Vrt_midend_wrap.h"
#include "verilated.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <tuple>
#include "midend/rt_midend_cpp.h"
#include "tb_env.h"

using NdReq = std::tuple<uint32_t, uint32_t, uint32_t>;  // src, dst, length

struct Stim {
    std::array<uint32_t, 5> counts, src, dst, len, sstride, dstride, reps;
    uint32_t ena;
};

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vrt_midend_wrap;
    idma_model::rt_midend_cpp<5, 32, 4, 2, 32> model;
    tb::Scoreboard<uint32_t, uint32_t, uint32_t> sb("rt_midend_nd");
    tb::ClockDriver<Vrt_midend_wrap> clk(dut);
    clk.reset(5);

    idma_model::rt_midend_cpp<5, 32, 4, 2, 32>::state st;

    // 事件 0 倒计时 3 拍，事件 1 倒计时 7 拍；其余事件关闭。
    Stim s;
    s.counts = {3, 7, 0, 0, 0};
    s.src    = {0x1000, 0x2000, 0, 0, 0};
    s.dst    = {0x3000, 0x4000, 0, 0, 0};
    s.len    = {100, 200, 0, 0, 0};
    s.sstride = {0, 0, 0, 0, 0};
    s.dstride = {0, 0, 0, 0, 0};
    s.reps    = {0, 0, 0, 0, 0};
    s.ena     = 0b00011;  // 启用事件 0、1

    auto drv = tb::MakeDriver([&](const Stim& v) {
        dut->event_counts_0 = v.counts[0];
        dut->event_counts_1 = v.counts[1];
        dut->event_counts_2 = v.counts[2];
        dut->event_counts_3 = v.counts[3];
        dut->event_counts_4 = v.counts[4];
        dut->src_addr_0 = v.src[0]; dut->src_addr_1 = v.src[1];
        dut->src_addr_2 = v.src[2]; dut->src_addr_3 = v.src[3];
        dut->src_addr_4 = v.src[4];
        dut->dst_addr_0 = v.dst[0]; dut->dst_addr_1 = v.dst[1];
        dut->dst_addr_2 = v.dst[2]; dut->dst_addr_3 = v.dst[3];
        dut->dst_addr_4 = v.dst[4];
        dut->length_0 = v.len[0]; dut->length_1 = v.len[1];
        dut->length_2 = v.len[2]; dut->length_3 = v.len[3];
        dut->length_4 = v.len[4];
        dut->src_1d_stride_0 = v.sstride[0]; dut->src_1d_stride_1 = v.sstride[1];
        dut->src_1d_stride_2 = v.sstride[2]; dut->src_1d_stride_3 = v.sstride[3];
        dut->src_1d_stride_4 = v.sstride[4];
        dut->dst_1d_stride_0 = v.dstride[0]; dut->dst_1d_stride_1 = v.dstride[1];
        dut->dst_1d_stride_2 = v.dstride[2]; dut->dst_1d_stride_3 = v.dstride[3];
        dut->dst_1d_stride_4 = v.dstride[4];
        dut->num_1d_reps_0 = v.reps[0]; dut->num_1d_reps_1 = v.reps[1];
        dut->num_1d_reps_2 = v.reps[2]; dut->num_1d_reps_3 = v.reps[3];
        dut->num_1d_reps_4 = v.reps[4];
        dut->event_ena = v.ena;
        dut->nd_req_ready_i = 1;
        dut->byp_req_valid_i = 0;
        dut->burst_rsp_valid_i = 1;
        dut->bypass_rsp_ready_i = 1;
        dut->eval();
    });
    auto mon = tb::MakeMonitor([&] {
        return NdReq{static_cast<uint32_t>(dut->nd_src_addr),
                     static_cast<uint32_t>(dut->nd_dst_addr),
                     static_cast<uint32_t>(dut->nd_length)};
    });

    drv.drive(s);

    // 模型事件配置
    idma_model::rt_midend_cpp<5, 32, 4, 2, 32>::inputs in;
    for (int c = 0; c < 5; ++c) {
        in.events[c].event_counts  = s.counts[c];
        in.events[c].src_addr      = s.src[c];
        in.events[c].dst_addr      = s.dst[c];
        in.events[c].length        = s.len[c];
        in.events[c].src_1d_stride = s.sstride[c];
        in.events[c].dst_1d_stride = s.dstride[c];
        in.events[c].num_1d_reps   = s.reps[c];
        in.events[c].event_ena     = ((s.ena >> c) & 1u) != 0;
    }
    in.nd_req_ready    = true;
    in.bypass_valid    = false;
    in.burst_rsp_valid = true;
    in.burst_rsp_ready = true;

    uint64_t cycle = 5;
    int seen = 0;
    const int max_cycles = 80;
    while (seen < 12 && cycle < static_cast<uint64_t>(max_cycles + 5)) {
        idma_model::rt_midend_cpp<5, 32, 4, 2, 32>::outputs out;
        const int lat = model.compute(in, out, st);
        if (out.nd_req_valid) {
            sb.push_expected(NdReq{out.nd_req.src_addr, out.nd_req.dst_addr,
                                   out.nd_req.length}, lat, cycle);
        }

        if (auto got = mon.sample_if(dut->nd_req_valid_o && dut->nd_req_ready_i)) {
            sb.check(*got, cycle);
            ++seen;
        }
        clk.tick();
        ++cycle;
    }

    const int sb_rc = sb.finish();
    const bool timeout = seen < 12;
    if (timeout)
        std::printf("[rt_midend] FAIL: 超时，仅收到 %d/12 笔 ND 请求\n", seen);
    delete dut;
    return (timeout || sb_rc != 0) ? 1 : 0;
}
