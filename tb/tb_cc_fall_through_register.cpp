// 对拍：cc_fall_through_register（直通寄存，空队同拍直通，LAT=0）
// StreamEnv：out_ready 恒 1 ⇒ 每拍空队直通，逐笔 resp-issue==0
#include "Vcc_fall_through_register_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <random>
#include <utility>
#include <vector>
#include "deps/common_cells/cc_fall_through_register_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    std::vector<uint32_t> stim;
    for (uint32_t i = 0; i < 16; ++i) stim.push_back(i * 0x55555556u);
    std::mt19937 rng(11);
    for (int i = 0; i < 200; ++i) stim.push_back(rng());

    cc_model::cc_fall_through_register_cpp<32> model;
    auto fn = [&](uint32_t x) {
        const auto din = cc_model::cc_data<32>::from_u64(x);
        cc_model::cc_data<32> dout;
        const int lat = model.compute(din, dout);
        return std::make_pair(static_cast<uint32_t>(dout.u64()), lat);
    };

    auto* dut = new Vcc_fall_through_register_wrap;
    tb::StreamEnv<Vcc_fall_through_register_wrap> env(dut);
    const int rc = env.run("cc_fall_through_register", stim, fn);
    delete dut;
    return rc;
}
