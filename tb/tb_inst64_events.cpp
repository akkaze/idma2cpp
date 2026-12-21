// 对拍：idma_inst64_events（性能事件组合逻辑，DataWidth=32、EnableObi=1）
// 覆盖 AW/AR/W/R/B 握手与 stall、OBI 读写、popcount 字节计数、busy。
// 纯组合，LAT=0；Driver/Monitor/Scoreboard 与其它叶子 TB 保持一致。
#include "Vinst64_events_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <tuple>
#include <vector>
#include "frontend/inst64/inst64_events_cpp.h"
#include "tb_env.h"

using Ev = std::tuple<
    uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,  // aw
    uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,  // ar
    uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,  // r
    uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,            // w
    uint32_t,                                                    // num_bytes_written
    uint32_t, uint32_t, uint32_t,                                // b
    uint32_t, uint32_t,                                          // obi
    uint32_t>;                                                   // dma_busy

struct Stim {
    bool     aw_valid = false, aw_ready = false;
    uint8_t  aw_len = 0, aw_size = 0;
    bool     ar_valid = false, ar_ready = false;
    uint8_t  ar_len = 0, ar_size = 0;
    bool     r_valid = false, r_ready = false;
    bool     w_valid = false, w_ready = false;
    uint32_t w_strb = 0;
    bool     b_valid = false, b_ready = false;
    bool     obi_req = false, obi_we = false, obi_gnt = false;
    bool     busy = false;
};

static Ev pack_model(const idma_model::inst64_events_cpp<32, true>::outputs& o) {
    return Ev{o.aw_valid, o.aw_ready, o.aw_done, o.aw_stall, o.aw_len, o.aw_size,
              o.ar_valid, o.ar_ready, o.ar_done, o.ar_stall, o.ar_len, o.ar_size,
              o.r_valid, o.r_ready, o.r_done, o.r_bw, o.r_stall, o.buf_r_stall,
              o.w_valid, o.w_ready, o.w_done, o.w_stall, o.buf_w_stall,
              o.num_bytes_written,
              o.b_valid, o.b_ready, o.b_done,
              o.obi_wr_req, o.obi_rd_req,
              o.dma_busy};
}

static Ev pack_dut(const Vinst64_events_wrap* dut) {
    return Ev{static_cast<uint32_t>(dut->aw_valid_o),
              static_cast<uint32_t>(dut->aw_ready_o),
              static_cast<uint32_t>(dut->aw_done_o),
              static_cast<uint32_t>(dut->aw_stall_o),
              static_cast<uint32_t>(dut->aw_len_o),
              static_cast<uint32_t>(dut->aw_size_o),
              static_cast<uint32_t>(dut->ar_valid_o),
              static_cast<uint32_t>(dut->ar_ready_o),
              static_cast<uint32_t>(dut->ar_done_o),
              static_cast<uint32_t>(dut->ar_stall_o),
              static_cast<uint32_t>(dut->ar_len_o),
              static_cast<uint32_t>(dut->ar_size_o),
              static_cast<uint32_t>(dut->r_valid_o),
              static_cast<uint32_t>(dut->r_ready_o),
              static_cast<uint32_t>(dut->r_done_o),
              static_cast<uint32_t>(dut->r_bw_o),
              static_cast<uint32_t>(dut->r_stall_o),
              static_cast<uint32_t>(dut->buf_r_stall_o),
              static_cast<uint32_t>(dut->w_valid_o),
              static_cast<uint32_t>(dut->w_ready_o),
              static_cast<uint32_t>(dut->w_done_o),
              static_cast<uint32_t>(dut->w_stall_o),
              static_cast<uint32_t>(dut->buf_w_stall_o),
              static_cast<uint32_t>(dut->num_bytes_written_o),
              static_cast<uint32_t>(dut->b_valid_o),
              static_cast<uint32_t>(dut->b_ready_o),
              static_cast<uint32_t>(dut->b_done_o),
              static_cast<uint32_t>(dut->obi_wr_req_o),
              static_cast<uint32_t>(dut->obi_rd_req_o),
              static_cast<uint32_t>(dut->dma_busy_o)};
}

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vinst64_events_wrap;
    idma_model::inst64_events_cpp<32, true> model;
    tb::Scoreboard<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                   uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                   uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                   uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                   uint32_t,
                   uint32_t, uint32_t, uint32_t,
                   uint32_t, uint32_t,
                   uint32_t> sb("inst64_events");

    auto drv = tb::MakeDriver([&](const Stim& s) {
        dut->aw_valid_i = s.aw_valid ? 1 : 0;
        dut->aw_len_i   = s.aw_len;
        dut->aw_size_i  = s.aw_size;
        dut->ar_valid_i = s.ar_valid ? 1 : 0;
        dut->ar_len_i   = s.ar_len;
        dut->ar_size_i  = s.ar_size;
        dut->r_ready_i  = s.r_ready ? 1 : 0;
        dut->w_valid_i  = s.w_valid ? 1 : 0;
        dut->w_strb_i   = s.w_strb;
        dut->b_ready_i  = s.b_ready ? 1 : 0;
        dut->aw_ready_i = s.aw_ready ? 1 : 0;
        dut->ar_ready_i = s.ar_ready ? 1 : 0;
        dut->r_valid_i  = s.r_valid ? 1 : 0;
        dut->w_ready_i  = s.w_ready ? 1 : 0;
        dut->b_valid_i  = s.b_valid ? 1 : 0;
        dut->obi_req_i  = s.obi_req ? 1 : 0;
        dut->obi_we_i   = s.obi_we ? 1 : 0;
        dut->obi_gnt_i  = s.obi_gnt ? 1 : 0;
        dut->busy_i     = s.busy ? 1 : 0;
        dut->eval();
    });
    auto mon = tb::MakeMonitor([&] { return pack_dut(dut); });

    std::vector<Stim> stimuli;

    // 静默
    stimuli.push_back(Stim{});

    // AW / AR
    { Stim s; s.aw_valid = true; s.aw_len = 7; s.aw_size = 2; stimuli.push_back(s); }
    { Stim s; s.aw_valid = true; s.aw_ready = true; s.aw_len = 3; s.aw_size = 1;
      stimuli.push_back(s); }
    { Stim s; s.ar_valid = true; s.ar_len = 9; s.ar_size = 3; stimuli.push_back(s); }
    { Stim s; s.ar_valid = true; s.ar_ready = true; s.ar_len = 5; s.ar_size = 0;
      stimuli.push_back(s); }

    // R / W / B
    { Stim s; s.r_valid = true; s.r_ready = true; stimuli.push_back(s); }
    { Stim s; s.r_ready = true; stimuli.push_back(s); }
    { Stim s; s.r_valid = true; stimuli.push_back(s); }
    { Stim s; s.w_valid = true; s.w_ready = true; s.w_strb = 0xF; stimuli.push_back(s); }
    { Stim s; s.w_valid = true; s.w_ready = true; s.w_strb = 0x5; stimuli.push_back(s); }
    { Stim s; s.w_valid = true; s.w_strb = 0xA; stimuli.push_back(s); }
    { Stim s; s.w_ready = true; stimuli.push_back(s); }
    { Stim s; s.b_valid = true; s.b_ready = true; stimuli.push_back(s); }

    // OBI / busy
    { Stim s; s.obi_req = true; s.obi_we = true; s.obi_gnt = true; stimuli.push_back(s); }
    { Stim s; s.obi_req = true; s.obi_we = false; s.obi_gnt = true; stimuli.push_back(s); }
    { Stim s; s.obi_req = true; s.obi_we = true; s.obi_gnt = false; stimuli.push_back(s); }
    { Stim s; s.busy = true; stimuli.push_back(s); }

    // 所有 strb 取值，覆盖 popcount 0..4
    for (uint32_t strb = 0; strb < 16; ++strb) {
        Stim s;
        s.w_valid = true;
        s.w_ready = true;
        s.w_strb = strb;
        stimuli.push_back(s);
    }

    // 随机
    uint32_t rng = 1;
    for (int i = 0; i < 300; ++i) {
        rng = rng * 1664525u + 1013904223u;
        Stim s;
        s.aw_valid = (rng & 1u) != 0;
        s.aw_ready = ((rng >> 1) & 1u) != 0;
        s.aw_len   = static_cast<uint8_t>(rng >> 8);
        s.aw_size  = static_cast<uint8_t>((rng >> 16) & 0x7u);
        s.ar_valid = ((rng >> 2) & 1u) != 0;
        s.ar_ready = ((rng >> 3) & 1u) != 0;
        s.ar_len   = static_cast<uint8_t>(rng >> 12);
        s.ar_size  = static_cast<uint8_t>((rng >> 20) & 0x7u);
        s.r_valid  = ((rng >> 4) & 1u) != 0;
        s.r_ready  = ((rng >> 5) & 1u) != 0;
        s.w_valid  = ((rng >> 6) & 1u) != 0;
        s.w_ready  = ((rng >> 7) & 1u) != 0;
        s.w_strb   = (rng >> 24) & 0xFu;
        s.b_valid  = ((rng >> 21) & 1u) != 0;
        s.b_ready  = ((rng >> 22) & 1u) != 0;
        s.obi_req  = ((rng >> 23) & 1u) != 0;
        s.obi_we   = ((rng >> 25) & 1u) != 0;
        s.obi_gnt  = ((rng >> 26) & 1u) != 0;
        s.busy     = ((rng >> 27) & 1u) != 0;
        stimuli.push_back(s);
    }

    uint64_t cycle = 0;
    for (const auto& s : stimuli) {
        drv.drive(s);

        idma_model::inst64_events_cpp<32, true>::inputs in;
        in.aw_valid = s.aw_valid;
        in.aw_len   = s.aw_len;
        in.aw_size  = s.aw_size;
        in.ar_valid = s.ar_valid;
        in.ar_len   = s.ar_len;
        in.ar_size  = s.ar_size;
        in.r_ready  = s.r_ready;
        in.w_valid  = s.w_valid;
        in.w_strb   = s.w_strb;
        in.b_ready  = s.b_ready;
        in.aw_ready = s.aw_ready;
        in.ar_ready = s.ar_ready;
        in.r_valid  = s.r_valid;
        in.w_ready  = s.w_ready;
        in.b_valid  = s.b_valid;
        in.obi_req  = s.obi_req;
        in.obi_we   = s.obi_we;
        in.obi_gnt  = s.obi_gnt;
        in.busy     = s.busy;

        idma_model::inst64_events_cpp<32, true>::outputs out;
        const int lat = model.compute(in, out);

        sb.push_expected(pack_model(out), lat, cycle);
        if (auto got = mon.sample_if(true))
            sb.check(*got, cycle);
        ++cycle;
    }

    const int rc = sb.finish();
    delete dut;
    return rc;
}
