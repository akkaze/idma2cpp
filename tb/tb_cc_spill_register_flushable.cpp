// 对拍：cc_spill_register_flushable（可 flush 两级寄存，LAT=1）
// StreamEnv：out_ready 恒 1 ⇒ A 槽稳态直通，逐笔 resp-issue==1
#include "Vcc_spill_register_flushable_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <random>
#include <utility>
#include <vector>
#include "deps/common_cells/cc_spill_register_flushable_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    std::vector<uint32_t> stim;
    for (uint32_t i = 0; i < 16; ++i) stim.push_back(i * 0x11111111u);
    std::mt19937 rng(3);
    for (int i = 0; i < 200; ++i) stim.push_back(rng());

    cc_model::cc_spill_register_flushable_cpp<32, false> model;
    auto fn = [&](uint32_t x) {
        const auto din = cc_model::cc_data<32>::from_u64(x);
        cc_model::cc_data<32> dout;
        const int lat = model.compute(din, dout);
        return std::make_pair(static_cast<uint32_t>(dout.u64()), lat);
    };

    auto* dut = new Vcc_spill_register_flushable_wrap;
    tb::StreamEnv<Vcc_spill_register_flushable_wrap> env(dut);
    const int rc = env.run("cc_spill_register_flushable", stim, fn);
    delete dut;
    return rc;
}
