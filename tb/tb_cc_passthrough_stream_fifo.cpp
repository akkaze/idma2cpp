// 对拍：cc_passthrough_stream_fifo（直通 stream FIFO，Depth=3、SameCycleRW=1，LAT=1）
// 与 dataflow_element 内部 lane 配置一致；StreamEnv：out_ready 恒 1
#include "Vcc_passthrough_stream_fifo_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <random>
#include <utility>
#include <vector>
#include "deps/common_cells/cc_passthrough_stream_fifo_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    std::vector<uint32_t> stim;
    for (uint32_t i = 0; i < 16; ++i) stim.push_back(i);
    std::mt19937 rng(7);
    for (int i = 0; i < 200; ++i) stim.push_back(rng() & 0xFF);

    cc_model::cc_passthrough_stream_fifo_cpp<8, 3, true> model;
    auto fn = [&](uint32_t x) {
        const auto din = cc_model::cc_data<8>::from_u64(x);
        cc_model::cc_data<8> dout;
        const int lat = model.compute(din, dout);
        return std::make_pair(static_cast<uint32_t>(dout.u64()), lat);
    };

    auto* dut = new Vcc_passthrough_stream_fifo_wrap;
    tb::StreamEnv<Vcc_passthrough_stream_fifo_wrap> env(dut);
    const int rc = env.run("cc_passthrough_stream_fifo", stim, fn);
    delete dut;
    return rc;
}
