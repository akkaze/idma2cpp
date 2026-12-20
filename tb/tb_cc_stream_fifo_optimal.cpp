// 对拍：cc_stream_fifo_optimal_wrap（Depth=2 → spill register 分支，LAT=1）
// Depth>2 分支由 cc_stream_fifo TB 与 error_handler（MetaFifoDepth=4）覆盖
#include "Vcc_stream_fifo_optimal_d2_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <random>
#include <utility>
#include <vector>
#include "deps/common_cells/cc_stream_fifo_optimal_wrap_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    std::vector<uint32_t> stim;
    for (uint32_t i = 0; i < 16; ++i) stim.push_back(i * 0x33333334u);
    std::mt19937 rng(9);
    for (int i = 0; i < 200; ++i) stim.push_back(rng());

    cc_model::cc_stream_fifo_optimal_wrap_cpp<32, 2> model;
    auto fn = [&](uint32_t x) {
        const auto din = cc_model::cc_data<32>::from_u64(x);
        cc_model::cc_data<32> dout;
        const int lat = model.compute(din, dout);
        return std::make_pair(static_cast<uint32_t>(dout.u64()), lat);
    };

    auto* dut = new Vcc_stream_fifo_optimal_d2_wrap;
    tb::StreamEnv<Vcc_stream_fifo_optimal_d2_wrap> env(dut);
    const int rc = env.run("cc_stream_fifo_optimal_d2", stim, fn);
    delete dut;
    return rc;
}
