// 对拍：cc_stream_fifo（标准 stream FIFO，Depth=4，LAT=1）
//
// 1) 稳态：StreamEnv + out_ready=1，验证 compute() 的恒等数据与 LAT=1。
// 2) 反压：逐拍驱动 valid/ready，比较 RTL 与带队列模型 step() 的
//    out_valid/out_data/in_ready/usage_o，覆盖满队列、空队列和同拍 push/pop。
#include "Vcc_stream_fifo_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <random>
#include <utility>
#include <vector>
#include "deps/common_cells/cc_stream_fifo_cpp.h"
#include "tb_env.h"

namespace {

constexpr int kDataWidth = 16;
constexpr int kDepth = 4;

int run_backpressure() {
    auto* dut = new Vcc_stream_fifo_wrap;
    tb::ClockDriver<Vcc_stream_fifo_wrap> clk(dut);
    cc_model::cc_stream_fifo_cpp<kDataWidth, kDepth> model;

    dut->in_valid = 0;
    dut->in_data = 0;
    dut->out_ready = 1;
    clk.reset(5);
    model.reset();

    constexpr int kNumStim = 64;
    uint32_t sent = 0, recv = 0;
    int errors = 0;

    auto check = [&](bool cond, const char* what, uint64_t cycle,
                     uint32_t got, uint32_t exp) {
        if (!cond) {
            std::printf("[cc_stream_fifo_bp] FAIL cycle=%llu %s got=%u exp=%u\n",
                        static_cast<unsigned long long>(cycle), what, got, exp);
            ++errors;
        }
    };

    for (uint64_t cycle = 0; cycle < 5000 && recv < kNumStim; ++cycle) {
        // 周期性地拉低 valid/ready，制造空拍、满队列和同拍 push/pop
        const bool in_valid = (sent < kNumStim) && ((cycle % 7) != 0);
        const uint32_t in_data = static_cast<uint32_t>(0x1000 + sent) & 0xFFFFu;
        const bool out_ready = ((cycle % 5) != 3);

        dut->in_valid = in_valid ? 1 : 0;
        dut->in_data = in_data;
        dut->out_ready = out_ready ? 1 : 0;
        dut->eval();

        const auto mo = model.step(
            in_valid, cc_model::cc_data<kDataWidth>::from_u64(in_data), out_ready);

        check(dut->out_valid == mo.out_valid, "out_valid", cycle,
              dut->out_valid, mo.out_valid);
        check(dut->in_ready == mo.in_ready, "in_ready", cycle,
              dut->in_ready, mo.in_ready);
        check(dut->usage_o == mo.usage, "usage", cycle,
              dut->usage_o, mo.usage);

        if (mo.out_valid) {
            check(dut->out_data == mo.out_data.u64(), "out_data", cycle,
                  dut->out_data, static_cast<uint32_t>(mo.out_data.u64()));
        }

        if (mo.push) ++sent;
        if (mo.pop) ++recv;

        clk.tick();
    }

    // 排空：停止输入，持续 ready，检查剩余数据顺序
    for (uint64_t cycle = 0; cycle < 1000 && !model.empty(); ++cycle) {
        dut->in_valid = 0;
        dut->in_data = 0;
        dut->out_ready = 1;
        dut->eval();

        const auto mo = model.step(
            false, cc_model::cc_data<kDataWidth>{}, true);
        check(dut->out_valid == mo.out_valid, "drain out_valid", cycle,
              dut->out_valid, mo.out_valid);
        check(dut->in_ready == mo.in_ready, "drain in_ready", cycle,
              dut->in_ready, mo.in_ready);
        check(dut->usage_o == mo.usage, "drain usage", cycle,
              dut->usage_o, mo.usage);
        if (mo.out_valid) {
            check(dut->out_data == mo.out_data.u64(), "drain out_data", cycle,
                  dut->out_data, static_cast<uint32_t>(mo.out_data.u64()));
            ++recv;
        }
        clk.tick();
    }

    if (sent != kNumStim || recv != kNumStim || !model.empty()) {
        std::printf("[cc_stream_fifo_bp] FAIL: sent=%u recv=%u model_empty=%d\n",
                    sent, recv, model.empty() ? 1 : 0);
        ++errors;
    }

    delete dut;
    std::printf("[cc_stream_fifo_bp] %s: sent=%u recv=%u\n",
                errors ? "FAIL" : "PASS", sent, recv);
    return errors ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    std::vector<uint32_t> stim;
    for (uint32_t i = 0; i < 16; ++i) stim.push_back(i);
    std::mt19937 rng(10);
    for (int i = 0; i < 200; ++i) stim.push_back(rng() & 0xFFFF);

    cc_model::cc_stream_fifo_cpp<kDataWidth, kDepth> model;
    auto fn = [&](uint32_t x) {
        const auto din = cc_model::cc_data<kDataWidth>::from_u64(x);
        cc_model::cc_data<kDataWidth> dout;
        const int lat = model.compute(din, dout);
        return std::make_pair(static_cast<uint32_t>(dout.u64()), lat);
    };

    int rc = 0;
    {
        auto* dut = new Vcc_stream_fifo_wrap;
        tb::StreamEnv<Vcc_stream_fifo_wrap> env(dut);
        rc |= env.run("cc_stream_fifo", stim, fn);
        delete dut;
    }
    rc |= run_backpressure();
    return rc;
}
