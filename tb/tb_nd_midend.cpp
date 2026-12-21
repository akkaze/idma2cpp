// 对拍：idma_nd_midend（ND → 1D 分解，NumDim=3）
// burst_req_ready 恒 1：第 k 个 burst 在请求后第 k 拍发射 ⇒ 逐笔延迟注解 = idx
// 全零传输（所有 reps==0）：不进 backend，同拍回 ND_MIDEND 错误响应
#include "Vnd_midend_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <tuple>
#include <vector>
#include "midend/nd_midend_cpp.h"
#include "tb_env.h"

using Burst = std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t>;
using Rsp   = std::tuple<uint32_t, uint32_t, uint32_t>;

struct NdStim {
    uint32_t src, dst, scale, len;
    uint32_t reps0, s0, d0, sc0;
    uint32_t reps1, s1, d1, sc1;
};

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vnd_midend_wrap;
    idma_model::nd_midend_cpp<3> model;
    tb::Scoreboard<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t> sb_burst("nd_burst");
    tb::Scoreboard<uint32_t, uint32_t, uint32_t> sb_rsp("nd_rsp");
    tb::ClockDriver<Vnd_midend_wrap> clk(dut);
    clk.reset(5);

    std::vector<NdStim> stims = {
        // 6 笔：3×2，d_req[0] 最内层
        {0x1000, 0x2000, 0x3000, 64, 3, 0x10, 0x20, 0x30, 2, 0x100, 0x200, 0x300},
        // 单笔：1×1
        {0x4000, 0x5000, 0x6000, 16, 1, 0x8, 0x8, 0x8, 1, 0x80, 0x80, 0x80},
        // 5 笔：高维 reps=0 被旁路
        {0x7000, 0x8000, 0x9000, 32, 5, 0x40, 0x40, 0x40, 0, 0, 0, 0},
        // 全零：错误响应，不发射 burst
        {0xA000, 0xB000, 0xC000, 128, 0, 0, 0, 0, 0, 0, 0, 0},
        // 6 笔：2×3
        {0xD000, 0xE000, 0xF000, 8, 2, 0x10, 0x10, 0x10, 3, 0x100, 0x100, 0x100},
    };

    int cycle = 5;
    for (const auto& st : stims) {
        idma_model::nd_midend_cpp<3>::nd_request nd;
        nd.src_addr = st.src;
        nd.dst_addr = st.dst;
        nd.scale_addr = st.scale;
        nd.length = st.len;
        nd.dims[0] = {st.reps0, st.s0, st.d0, st.sc0};
        nd.dims[1] = {st.reps1, st.s1, st.d1, st.sc1};

        std::vector<idma_model::nd_midend_cpp<3>::burst> list;
        const int lat = model.compute(nd, list);
        (void)lat;

        if (list.empty()) {
            // 全零传输：期望 ND_MIDEND 错误响应（同拍，LAT=0）
            sb_rsp.push_expected(Rsp{1, 1, idma_model::ERR_ND_MIDEND}, 0, cycle);
            dut->src_addr = st.src; dut->dst_addr = st.dst;
            dut->scale_addr = st.scale; dut->length = st.len;
            dut->reps_0 = st.reps0; dut->src_strides_0 = st.s0;
            dut->dst_strides_0 = st.d0; dut->scale_strides_0 = st.sc0;
            dut->reps_1 = st.reps1; dut->src_strides_1 = st.s1;
            dut->dst_strides_1 = st.d1; dut->scale_strides_1 = st.sc1;
            dut->nd_req_valid_i = 1;
            dut->nd_rsp_ready_i = 1;
            dut->burst_req_ready_i = 1;
            dut->eval();
            sb_rsp.check(Rsp{dut->nd_rsp_valid_o, dut->nd_rsp_error,
                             dut->nd_rsp_err_type}, cycle);
            clk.tick();
            ++cycle;
            continue;
        }

        // 逐笔期望：第 k 笔延迟注解 = idx（ready 恒 1 时第 k 拍发射）
        for (const auto& b : list) {
            sb_burst.push_expected(Burst{static_cast<uint32_t>(b.src_addr),
                                         static_cast<uint32_t>(b.dst_addr),
                                         static_cast<uint32_t>(b.scale_addr),
                                         static_cast<uint32_t>(b.length),
                                         b.last ? 1u : 0u}, b.idx, cycle);
        }

        bool accepted = false;
        while (!accepted) {
            dut->src_addr = st.src; dut->dst_addr = st.dst;
            dut->scale_addr = st.scale; dut->length = st.len;
            dut->reps_0 = st.reps0; dut->src_strides_0 = st.s0;
            dut->dst_strides_0 = st.d0; dut->scale_strides_0 = st.sc0;
            dut->reps_1 = st.reps1; dut->src_strides_1 = st.s1;
            dut->dst_strides_1 = st.d1; dut->scale_strides_1 = st.sc1;
            dut->nd_req_valid_i = 1;
            dut->nd_rsp_ready_i = 1;
            dut->burst_req_ready_i = 1;
            dut->eval();
            if (dut->burst_req_valid_o && dut->burst_req_ready_i) {
                sb_burst.check(Burst{dut->burst_src_addr, dut->burst_dst_addr,
                                     dut->burst_scale_addr, dut->burst_length,
                                     dut->burst_last}, cycle);
            }
            accepted = dut->nd_req_ready_o;
            clk.tick();
            ++cycle;
        }
    }

    const int burst_rc = sb_burst.finish();
    const int rsp_rc   = sb_rsp.finish();
    const int rc = (burst_rc != 0 || rsp_rc != 0) ? 1 : 0;
    delete dut;
    return rc;
}
