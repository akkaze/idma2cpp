// 步骤① 对拍：idma_legalizer_pow2_splitter（纯组合，LAT=0）
// Driver 驱动 addr/length/length_larger；Monitor 同拍采样 bytes_to_transfer；
// Scoreboard 验证功能与 lat=0。
#include "Vlegalizer_pow2_splitter_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <tuple>
#include <vector>
#include "backend/legalizer_pow2_splitter_cpp.h"
#include "tb_env.h"

struct Stim {
    uint32_t addr;
    uint32_t length;
    bool     length_larger;
};

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vlegalizer_pow2_splitter_wrap;
    idma_model::legalizer_pow2_splitter_cpp<> model;

    tb::Scoreboard<uint32_t> sb("legalizer_pow2_splitter");
    auto drv = tb::MakeDriver([&](uint32_t addr, uint32_t length, bool larger) {
        dut->addr = addr;
        dut->length = length;
        dut->length_larger = larger;
        dut->eval();
    });
    auto mon = tb::MakeMonitor([&] {
        return std::tuple<uint32_t>{dut->bytes_to_transfer};
    });

    std::vector<Stim> stimuli = {
        {0, 0, false}, {0, 8, false}, {1, 8, false},
        {3, 100, true}, {4, 100, true}, {8, 5, false},
        {2, 0, false}, {15, 7, false}, {15, 1, true},
        {4, 1, false}, {7, 3, false}, {12, 16, false},
    };

    uint32_t rng = 1;
    for (int i = 0; i < 200; ++i) {
        rng = rng * 1664525u + 1013904223u;
        stimuli.push_back({
            rng & 0xFu,
            (rng >> 8) & 0x3Fu,
            ((rng >> 16) & 1u) != 0
        });
    }

    uint64_t cycle = 0;
    for (const auto& s : stimuli) {
        drv.drive(s.addr, s.length, s.length_larger);

        uint32_t exp_bytes = 0;
        const int lat = model.compute(s.addr, s.length, s.length_larger, exp_bytes);

        sb.push_expected(std::tuple<uint32_t>{exp_bytes}, lat, cycle);
        if (auto out = mon.sample_if(true))
            sb.check(*out, cycle);
        ++cycle;
    }

    int rc = sb.finish();
    delete dut;
    return rc;
}
