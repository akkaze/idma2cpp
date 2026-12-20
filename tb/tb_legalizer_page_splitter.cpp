// 步骤③ 对拍：idma_legalizer_page_splitter（纯组合，LAT=0）
#include "Vlegalizer_page_splitter_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <tuple>
#include <vector>
#include "backend/legalizer_page_splitter_cpp.h"
#include "tb_env.h"

struct Stim {
    uint32_t addr;
    bool     not_bursting;
    bool     reduce_len;
    uint32_t max_llen;
};

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vlegalizer_page_splitter_wrap;
    idma_model::legalizer_page_splitter_cpp<> model;

    tb::Scoreboard<uint32_t> sb("legalizer_page_splitter");
    auto drv = tb::MakeDriver([&](uint32_t addr, bool nb, bool rl, uint32_t ml) {
        dut->addr = addr;
        dut->not_bursting = nb;
        dut->reduce_len = rl;
        dut->max_llen = ml & 0x7u;
        dut->eval();
    });
    auto mon = tb::MakeMonitor([&] {
        return std::tuple<uint32_t>{dut->num_bytes_to_pb};
    });

    std::vector<Stim> stimuli = {
        {0,  true,  false, 0}, {0,  false, false, 0},
        {1,  true,  false, 0}, {3,  false, false, 0},
        {31, false, false, 0}, {32, false, false, 0},
        {63, false, true,  0}, {63, false, true,  3},
        {63, false, true,  7}, {0,  false, true,  7},
        {17, true,  true,  7}, {33, false, false, 0},
    };

    uint32_t rng = 1;
    for (int i = 0; i < 200; ++i) {
        rng = rng * 1664525u + 1013904223u;
        stimuli.push_back({
            rng & 0x3Fu,
            ((rng >> 8) & 1u) != 0,
            ((rng >> 9) & 1u) != 0,
            (rng >> 10) & 0x7u
        });
    }

    uint64_t cycle = 0;
    for (const auto& s : stimuli) {
        drv.drive(s.addr, s.not_bursting, s.reduce_len, s.max_llen);

        uint32_t exp_bytes = 0;
        const int lat = model.compute(s.addr, s.not_bursting, s.reduce_len,
                                      s.max_llen, exp_bytes);

        sb.push_expected(std::tuple<uint32_t>{exp_bytes}, lat, cycle);
        if (auto out = mon.sample_if(true))
            sb.check(*out, cycle);
        ++cycle;
    }

    int rc = sb.finish();
    delete dut;
    return rc;
}
