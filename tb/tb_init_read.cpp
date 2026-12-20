// 步骤④ 对拍：idma_init_read（纯组合，LAT=0）
#include "Vinit_read_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <tuple>
#include <vector>
#include "backend/init_read_cpp.h"
#include "tb_env.h"

using Out = std::tuple<
    uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
    uint32_t, uint64_t, uint32_t, uint32_t,
    uint16_t, uint32_t, uint64_t, uint64_t>;

static Out pack(const idma_model::init_read_cpp::outputs& o) {
    return {
        o.r_dp_ready, o.r_dp_valid,
        o.r_dp_rsp_resp, o.r_dp_rsp_last, o.r_dp_rsp_first,
        o.read_meta_ready, o.read_req_chan, o.read_req_valid,
        o.read_req_rsp_ready, o.buffer_in_valid, o.buffer_in_beat,
        o.buffer_in_lo, o.buffer_in_hi
    };
}

struct Stim {
    uint32_t offset, tailer, shift;
    bool     r_dp_valid, r_dp_ready;
    uint64_t meta_chan;
    bool     meta_valid;
    uint64_t data_lo, data_hi;
    bool     rsp_valid, rsp_req_ready;
    uint16_t buffer_ready;
};

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vinit_read_wrap;
    idma_model::init_read_cpp model;
    tb::Scoreboard<
        uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
        uint32_t, uint64_t, uint32_t, uint32_t,
        uint16_t, uint32_t, uint64_t, uint64_t> sb("init_read");

    auto drv = tb::MakeDriver([&](const Stim& s) {
        dut->r_dp_offset       = s.offset;
        dut->r_dp_tailer       = s.tailer;
        dut->r_dp_shift        = s.shift;
        dut->r_dp_valid        = s.r_dp_valid;
        dut->r_dp_ready        = s.r_dp_ready;
        dut->meta_req_chan     = s.meta_chan;
        dut->meta_valid        = s.meta_valid;
        dut->read_rsp_data_lo  = s.data_lo;
        dut->read_rsp_data_hi  = s.data_hi;
        dut->read_rsp_valid    = s.rsp_valid;
        dut->read_rsp_req_ready = s.rsp_req_ready;
        dut->buffer_in_ready   = s.buffer_ready;
        dut->eval();
    });
    auto mon = tb::MakeMonitor([&] {
        return Out{
            (uint32_t)dut->r_dp_ready_o,
            (uint32_t)dut->r_dp_valid_o,
            (uint32_t)dut->r_dp_rsp_resp,
            (uint32_t)dut->r_dp_rsp_last,
            (uint32_t)dut->r_dp_rsp_first,
            (uint32_t)dut->read_meta_ready,
            (uint64_t)dut->read_req_chan,
            (uint32_t)dut->read_req_valid,
            (uint32_t)dut->read_req_rsp_ready,
            (uint16_t)dut->buffer_in_valid,
            (uint32_t)dut->buffer_in_beat,
            (uint64_t)dut->buffer_in_lo,
            (uint64_t)dut->buffer_in_hi
        };
    });

    std::vector<Stim> stimuli = {
        {0, 0, 0, true, true, 0x0123456789abcdefull, true,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, true, true, 0xffff},
        {0, 4, 0, true, true, 0x1122334455667788ull, true,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, true, true, 0xffff},
        {4, 0, 0, true, true, 0x2233445566778899ull, false,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, true, true, 0xffff},
        {4, 0, 4, true, true, 0x33445566778899aaull, true,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, true, true, 0xffff},
        {0, 8, 0, true, true, 0x445566778899aabbull, true,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, true, false, 0xffff},
        {0, 0, 8, true, true, 0x5566778899aabbccull, true,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, false, true, 0xffff},
        {2, 2, 2, true, true, 0x66778899aabbccddull, true,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, true, true, 0x000f},
        {6, 0, 3, true, false, 0x778899aabbccddeeull, true,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, true, true, 0x00ff},
        {15, 15, 15, true, true, 0x8899aabbccddeeffull, true,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, true, true, 0xffff},
        {0, 0, 0, false, false, 0x99aabbccddeeff00ull, false,
         0, 0, false, false, 0x0000},
        {1, 0, 1, true, false, 0xaabbccddeeff0011ull, true,
         0x0123456789abcdefull, 0xfedcba9876543210ull, true, true, 0x8001},
        {0, 1, 0, false, true, 0xbbccddeeff001122ull, true,
         0x0123456789abcdefull, 0xfedcba9876543210ull, false, true, 0xfffe},
    };

    uint32_t rng = 1;
    for (int i = 0; i < 300; ++i) {
        rng = rng * 1664525u + 1013904223u;
        uint64_t x = ((uint64_t)rng << 32) ^ (rng * 2654435761u);
        Stim s;
        s.offset = rng & 0xFu;
        s.tailer = (rng >> 4) & 0xFu;
        s.shift = (rng >> 8) & 0xFu;
        s.r_dp_valid = ((rng >> 12) & 1u) != 0;
        s.r_dp_ready = ((rng >> 13) & 1u) != 0;
        s.meta_chan = x;
        s.meta_valid = ((rng >> 14) & 1u) != 0;
        s.data_lo = x * 0x9E3779B97F4A7C15ull;
        s.data_hi = x ^ 0xD1B54A32D192ED03ull;
        s.rsp_valid = ((rng >> 15) & 1u) != 0;
        s.rsp_req_ready = ((rng >> 16) & 1u) != 0;
        s.buffer_ready = (uint16_t)(rng ^ (rng >> 16));
        stimuli.push_back(s);
    }

    uint64_t cycle = 0;
    for (const auto& s : stimuli) {
        drv.drive(s);

        idma_model::init_read_cpp::inputs in{
            s.offset, s.tailer, s.shift,
            s.r_dp_valid, s.r_dp_ready,
            s.meta_chan, s.meta_valid,
            s.data_lo, s.data_hi,
            s.rsp_valid, s.rsp_req_ready,
            s.buffer_ready
        };
        idma_model::init_read_cpp::outputs exp;
        const int lat = model.compute(in, exp);

        sb.push_expected(pack(exp), lat, cycle);
        if (auto out = mon.sample_if(true))
            sb.check(*out, cycle);
        ++cycle;
    }

    int rc = sb.finish();
    delete dut;
    return rc;
}
