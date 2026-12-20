// 步骤⑤ 对拍：idma_init_write（纯组合，LAT=0）
#include "Vinit_write_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <tuple>
#include <vector>
#include "backend/init_write_cpp.h"
#include "tb_env.h"

using Out = std::tuple<
    uint32_t, uint32_t, uint32_t,
    uint32_t, uint32_t, uint32_t, uint32_t,
    uint64_t, uint64_t, uint16_t, uint32_t,
    uint32_t, uint32_t, uint32_t,
    uint16_t, uint16_t, uint16_t>;

static Out pack(const idma_model::init_write_cpp::outputs& o) {
    return {
        o.w_dp_ready, o.w_dp_valid, o.w_dp_rsp,
        o.write_meta_ready, o.write_req_valid, o.write_req_cfg, o.write_req_id,
        o.write_req_term_lo, o.write_req_term_hi, o.write_req_strb,
        o.write_req_rsp_ready,
        o.w_chan_valid, o.w_chan_ready, o.w_chan_first,
        o.buffer_out_ready, o.buffer_out_offer, o.buffer_out_consumed
    };
}

struct Stim {
    uint32_t offset, tailer;
    bool     w_dp_valid, w_dp_ready, dp_poison;
    bool     meta_valid;
    uint32_t meta_cfg, meta_id;
    uint64_t meta_term_lo, meta_term_hi;
    uint16_t meta_strb;
    bool     rsp_req_ready, rsp_valid;
    uint64_t buffer_lo, buffer_hi;
    uint16_t buffer_valid;
};

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vinit_write_wrap;
    idma_model::init_write_cpp model;
    tb::Scoreboard<
        uint32_t, uint32_t, uint32_t,
        uint32_t, uint32_t, uint32_t, uint32_t,
        uint64_t, uint64_t, uint16_t, uint32_t,
        uint32_t, uint32_t, uint32_t,
        uint16_t, uint16_t, uint16_t> sb("init_write");

    auto drv = tb::MakeDriver([&](const Stim& s) {
        dut->w_dp_offset        = s.offset;
        dut->w_dp_tailer        = s.tailer;
        dut->w_dp_valid         = s.w_dp_valid;
        dut->w_dp_ready         = s.w_dp_ready;
        dut->dp_poison          = s.dp_poison;
        dut->meta_cfg           = s.meta_cfg;
        dut->meta_id            = s.meta_id;
        dut->meta_term_lo       = s.meta_term_lo;
        dut->meta_term_hi       = s.meta_term_hi;
        dut->meta_strb          = s.meta_strb;
        dut->meta_valid         = s.meta_valid;
        dut->write_rsp_req_ready = s.rsp_req_ready;
        dut->write_rsp_rsp_valid = s.rsp_valid;
        dut->buffer_out_lo      = s.buffer_lo;
        dut->buffer_out_hi      = s.buffer_hi;
        dut->buffer_out_valid   = s.buffer_valid;
        dut->eval();
    });
    auto mon = tb::MakeMonitor([&] {
        return Out{
            (uint32_t)dut->w_dp_ready_o,
            (uint32_t)dut->w_dp_valid_o,
            (uint32_t)dut->w_dp_rsp_o,
            (uint32_t)dut->write_meta_ready,
            (uint32_t)dut->write_req_valid,
            (uint32_t)dut->write_req_cfg,
            (uint32_t)dut->write_req_id,
            (uint64_t)dut->write_req_term_lo,
            (uint64_t)dut->write_req_term_hi,
            (uint16_t)dut->write_req_strb,
            (uint32_t)dut->write_req_rsp_ready,
            (uint32_t)dut->w_chan_valid,
            (uint32_t)dut->w_chan_ready,
            (uint32_t)dut->w_chan_first,
            (uint16_t)dut->buffer_out_ready,
            (uint16_t)dut->buffer_out_offer,
            (uint16_t)dut->buffer_out_consumed
        };
    });

    std::vector<Stim> stimuli = {
        {0, 0, true, true, false, true, 0x12, 3,
         0x1111222233334444ull, 0x5555666677778888ull, 0xffff, true, false,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, 0xffff},
        {0, 4, true, true, false, true, 0x23, 4,
         0, 0, 0, true, false,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, 0x000f},
        {4, 0, true, true, false, true, 0x34, 5,
         0, 0, 0, true, false,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, 0xfff0},
        {4, 8, true, true, false, true, 0x45, 6,
         0, 0, 0, true, false,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, 0x00f0},
        {0, 4, true, true, false, true, 0x56, 7,
         0, 0, 0, true, false,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, 0x000e},
        {0, 0, true, true, true, true, 0x67, 8,
         0, 0, 0, true, false,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, 0xffff},
        {0, 0, true, true, false, true, 0x78, 9,
         0, 0, 0, false, false,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, 0xffff},
        {0, 0, false, true, false, true, 0x89, 10,
         0, 0, 0, true, false,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, 0xffff},
        {0, 0, true, true, false, false, 0x9a, 11,
         0, 0, 0, true, false,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, 0xffff},
        {2, 6, true, true, false, true, 0xab, 12,
         0, 0, 0, true, true,
         0x0123456789abcdefull, 0xfedcba9876543210ull, 0x0f0f},
        {0, 0, true, false, false, true, 0xbc, 13,
         0, 0, 0, true, false,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, 0x0000},
        {15, 15, true, true, false, true, 0xcd, 14,
         0, 0, 0, true, false,
         0x1122334455667788ull, 0x99aabbccddeeff00ull, 0xffff},
    };

    uint32_t rng = 1;
    for (int i = 0; i < 300; ++i) {
        rng = rng * 1664525u + 1013904223u;
        const uint64_t x = ((uint64_t)rng << 32) ^ (rng * 2654435761u);
        Stim s;
        s.offset = rng & 0xFu;
        s.tailer = (rng >> 4) & 0xFu;
        s.w_dp_valid = ((rng >> 8) & 1u) != 0;
        s.w_dp_ready = ((rng >> 9) & 1u) != 0;
        s.dp_poison = ((rng >> 10) & 1u) != 0;
        s.meta_valid = ((rng >> 11) & 1u) != 0;
        s.meta_cfg = rng & 0xFFu;
        s.meta_id = (rng >> 12) & 0xFu;
        s.meta_term_lo = x * 0x9E3779B97F4A7C15ull;
        s.meta_term_hi = x ^ 0xD1B54A32D192ED03ull;
        s.meta_strb = (uint16_t)(rng ^ (rng >> 16));
        s.rsp_req_ready = ((rng >> 13) & 1u) != 0;
        s.rsp_valid = ((rng >> 14) & 1u) != 0;
        s.buffer_lo = x * 0xBF58476D1CE4E5B9ull;
        s.buffer_hi = x ^ 0x94D049BB133111EBull;
        s.buffer_valid = (uint16_t)(rng ^ (rng >> 8));
        stimuli.push_back(s);
    }

    uint64_t cycle = 0;
    for (const auto& s : stimuli) {
        drv.drive(s);

        idma_model::init_write_cpp::inputs in{
            s.offset, s.tailer, s.w_dp_valid, s.w_dp_ready, s.dp_poison,
            s.meta_valid, s.meta_cfg, s.meta_id,
            s.meta_term_lo, s.meta_term_hi, s.meta_strb,
            s.rsp_req_ready, s.rsp_valid,
            s.buffer_lo, s.buffer_hi, s.buffer_valid
        };
        idma_model::init_write_cpp::outputs exp;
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
