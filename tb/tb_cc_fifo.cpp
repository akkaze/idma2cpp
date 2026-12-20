// 对拍：cc_fifo（核心存储 FIFO，原始 push/pop 端口，LAT=1）
// 稳态流水：push 从 cycle 0 起、pop 从 cycle 1 起，占用恒为 1 ⇒ 逐笔 resp-issue==1
// 队列占用/反压行为属握手细节（外置给顶层事件仿真器），此处验证恒等功能 + latency
#include "Vcc_fifo_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <tuple>
#include <vector>
#include "deps/common_cells/cc_fifo_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vcc_fifo_wrap;
    cc_model::cc_fifo_cpp<16, false> model;
    tb::Scoreboard<uint32_t> sb("cc_fifo");
    tb::ClockDriver<Vcc_fifo_wrap> clk(dut);
    clk.reset(5);

    // 复位态：空、不满
    if (dut->empty_o != 1 || dut->full_o != 0) {
        std::printf("[TB] FAIL: 复位态 empty=%d full=%d，期望 1/0\n",
                    (int)dut->empty_o, (int)dut->full_o);
        delete dut;
        return 1;
    }

    for (int t = 0; t < 300; ++t) {
        uint32_t rng = static_cast<uint32_t>(t) * 1664525u + 1013904223u;
        rng ^= rng >> 16;
        const uint32_t d = rng & 0xFFFF;

        dut->push    = 1;
        dut->in_data = d;
        dut->pop     = (t >= 1) ? 1 : 0;
        dut->eval();

        cc_model::cc_data<16> din = cc_model::cc_data<16>::from_u64(d);
        cc_model::cc_data<16> dout;
        const int lat = model.compute(din, dout);
        sb.push_expected(std::tuple<uint32_t>{static_cast<uint32_t>(dout.u64())}, lat, t);

        // Monitor：pop 有效拍采样 out_data（稳态下每拍非空）
        if (t >= 1)
            sb.check(std::tuple<uint32_t>{static_cast<uint32_t>(dut->out_data)}, t);
        clk.tick();
    }

    // 收尾：最后一笔在循环结束后一拍可见
    dut->push = 0;
    dut->pop  = 1;
    dut->eval();
    sb.check(std::tuple<uint32_t>{static_cast<uint32_t>(dut->out_data)}, 300);

    const int rc = sb.finish();
    delete dut;
    return rc;
}
