// 对拍：cc_stream_fifo（标准 stream FIFO，Depth=4，LAT=1）
// StreamEnv：out_ready 恒 1 ⇒ 稳态占用 1，逐笔 resp-issue==1
#include "Vcc_stream_fifo_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <random>
#include <utility>
#include <vector>
#include "deps/common_cells/cc_stream_fifo_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    std::vector<uint32_t> stim;
    for (uint32_t i = 0; i < 16; ++i) stim.push_back(i);
    std::mt19937 rng(10);
    for (int i = 0; i < 200; ++i) stim.push_back(rng() & 0xFFFF);

    cc_model::cc_stream_fifo_cpp<16, 4> model;
    auto fn = [&](uint32_t x) {
        const auto din = cc_model::cc_data<16>::from_u64(x);
        cc_model::cc_data<16> dout;
        const int lat = model.compute(din, dout);
        return std::make_pair(static_cast<uint32_t>(dout.u64()), lat);
    };

    auto* dut = new Vcc_stream_fifo_wrap;
    tb::StreamEnv<Vcc_stream_fifo_wrap> env(dut);
    const int rc = env.run("cc_stream_fifo", stim, fn);
    delete dut;
    return rc;
}
