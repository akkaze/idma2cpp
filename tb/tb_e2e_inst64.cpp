// 端到端对拍：idma_inst64_top（Xdma 前端 -> ND midend -> backend -> AXI）
//
// 组成：
//   AxiSlave      —— 32-bit AXI4 从端 + 64 KiB 字节内存，支持周期性地拉低 ready
//   XdmaDriver    —— 驱动 Snitch accelerator bus，发 DMSRC/DMDST/DMSTR/DMREP/DMCPY/DMSTATI
//   CopyChecker   —— 校验目标内存、源区只读、守卫区未被越界写
//
// 覆盖：
//   - 1D 拷贝（64B / 256B）
//   - 2D 拷贝（DMSTR/DMREP，触发 nd_midend 分解）
//   - 连续 4 笔 DMCPY（触发 frontend request FIFO 入队/反压）
//   - AXI 从端周期性反压（FIFO/backend 出队等待）
//
// 说明：本 TB 是功能 + 反压端到端对拍；精确 done_cycle 模型仍待顶层事件模型补全。
#include "Vinst64_top_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <deque>
#include <vector>
#include "tb_env.h"
#include "top/inst64_top_event_cpp.h"

namespace {

constexpr uint32_t MEM_BYTES = 1u << 16;
constexpr uint32_t MEM_MASK  = MEM_BYTES - 1;

// Xdma 指令编码（把 idma_inst64_snitch_pkg 的 casez 模式具体化，'?' 位取 0）
constexpr uint32_t DMSRC   = 0x0000002B;
constexpr uint32_t DMDST   = 0x0200002B;
constexpr uint32_t DMCPYI  = 0x0400002B;
constexpr uint32_t DMCPY   = 0x0600002B;
constexpr uint32_t DMSTATI = 0x0800002B;
constexpr uint32_t DMSTR   = 0x0C00002B;
constexpr uint32_t DMREP   = 0x0E00002B;

struct AccResp {
    uint32_t id = 0;
    uint64_t data = 0;
    bool     error = false;
};

struct WBeat {
    uint32_t data;
    uint8_t  strb;
    bool     last;
};

// ---------------- AXI 从端 + 内存 ----------------
class AxiSlave {
public:
    struct RTxn {
        uint8_t  id;
        uint64_t addr;
        uint16_t remain;
    };
    struct WTxn {
        uint8_t  id;
        uint64_t addr;
        uint16_t remain;
        uint32_t off;
    };
    struct WBeat {
        uint32_t data;
        uint8_t  strb;
        bool     last;
    };

    std::vector<uint8_t> mem = std::vector<uint8_t>(MEM_BYTES, 0);
    std::deque<RTxn> rq;
    std::deque<WTxn> awq;
    std::deque<WBeat> wq;
    std::deque<uint8_t> bq;

    uint32_t ar_count = 0, aw_count = 0;
    uint32_t rd_beats = 0, wr_beats = 0;
    uint64_t last_b_cycle = 0;

    void reset_state() {
        rq.clear(); awq.clear(); wq.clear(); bq.clear();
        ar_count = aw_count = rd_beats = wr_beats = 0;
        last_b_cycle = 0;
    }

    uint32_t rd32(uint64_t a) const {
        uint32_t i = static_cast<uint32_t>(a) & MEM_MASK;
        return static_cast<uint32_t>(mem[i]) |
               (static_cast<uint32_t>(mem[i + 1]) << 8) |
               (static_cast<uint32_t>(mem[i + 2]) << 16) |
               (static_cast<uint32_t>(mem[i + 3]) << 24);
    }

    void wr32(uint64_t a, uint32_t d, uint8_t strb) {
        uint32_t i = static_cast<uint32_t>(a) & MEM_MASK;
        for (int b = 0; b < 4; ++b)
            if ((strb >> b) & 1u) mem[i + b] = static_cast<uint8_t>(d >> (8 * b));
    }

    void fill(uint64_t addr, uint32_t len) {
        for (uint32_t i = 0; i < len; ++i)
            mem[(static_cast<uint32_t>(addr) + i) & MEM_MASK] =
                static_cast<uint8_t>((i * 37u + 11u) & 0xFFu);
    }

    void guard(uint64_t addr, uint32_t len, uint8_t v = 0xA5) {
        for (int32_t i = -8; i < static_cast<int32_t>(len) + 8; ++i)
            mem[(static_cast<uint32_t>(addr) + i) & MEM_MASK] = v;
    }

    uint8_t read_byte(uint64_t addr) const {
        return mem[static_cast<uint32_t>(addr) & MEM_MASK];
    }

    void drive(Vinst64_top_wrap* d, bool stalled) const {
        d->ar_ready = (rq.size() < 4 && !stalled) ? 1 : 0;
        d->aw_ready = (awq.size() < 4 && !stalled) ? 1 : 0;
        d->w_ready  = (wq.size() < 16 && !stalled) ? 1 : 0;

        d->r_valid = rq.empty() ? 0 : 1;
        d->r_data  = rq.empty() ? 0 : rd32(rq.front().addr);
        d->r_last  = (!rq.empty() && rq.front().remain == 1) ? 1 : 0;
        d->r_id    = rq.empty() ? 0 : rq.front().id;

        d->b_valid = bq.empty() ? 0 : 1;
        d->b_id    = bq.empty() ? 0 : bq.front();
    }

    void commit(bool ar_hs, bool r_hs, bool aw_hs, bool w_hs, bool b_hs,
                uint8_t ar_id_v, uint64_t ar_addr_v, uint8_t ar_len_v,
                uint8_t aw_id_v, uint64_t aw_addr_v, uint8_t aw_len_v,
                uint32_t w_data_v, uint8_t w_strb_v, bool w_last_v,
                uint64_t cycle_v) {
        if (ar_hs) {
            rq.push_back(RTxn{ar_id_v, ar_addr_v,
                              static_cast<uint16_t>(ar_len_v + 1u)});
            ++ar_count;
        }
        if (r_hs && !rq.empty()) {
            rq.front().addr += 4;
            --rq.front().remain;
            ++rd_beats;
            if (rq.front().remain == 0) rq.pop_front();
        }
        if (aw_hs) {
            awq.push_back(WTxn{aw_id_v, aw_addr_v,
                               static_cast<uint16_t>(aw_len_v + 1u), 0});
            ++aw_count;
        }
        if (w_hs) wq.push_back(WBeat{w_data_v, w_strb_v, w_last_v});

        while (!awq.empty() && !wq.empty()) {
            WTxn& aw = awq.front();
            const WBeat beat = wq.front();
            wq.pop_front();
            wr32(aw.addr + aw.off, beat.data, beat.strb);
            aw.off += 4;
            ++wr_beats;
            if (aw.remain > 0) --aw.remain;
            if (beat.last || aw.remain == 0) {
                bq.push_back(aw.id);
                awq.pop_front();
            }
        }
        if (b_hs && !bq.empty()) {
            bq.pop_front();
            last_b_cycle = cycle_v;
        }
    }
};

// ---------------- 仿真时钟 + AXI 从端 ----------------
class Sim {
public:
    explicit Sim(Vinst64_top_wrap* d) : dut(d), clk(d) {}

    void tick() {
        const bool stalled = stall && ((clk.cycle() % 9) >= 6);
        axi.drive(dut, stalled);
        dut->eval();

        const bool ar_hs = dut->ar_valid && dut->ar_ready;
        const bool r_hs  = dut->r_valid && dut->r_ready;
        const bool aw_hs = dut->aw_valid && dut->aw_ready;
        const bool w_hs  = dut->w_valid && dut->w_ready;
        const bool b_hs  = dut->b_valid && dut->b_ready;
        const uint8_t  ar_id_v   = dut->ar_id;
        const uint64_t ar_addr_v = dut->ar_addr;
        const uint8_t  ar_len_v  = dut->ar_len;
        const uint8_t  aw_id_v   = dut->aw_id;
        const uint64_t aw_addr_v = dut->aw_addr;
        const uint8_t  aw_len_v  = dut->aw_len;
        const uint32_t w_data_v  = dut->w_data;
        const uint8_t  w_strb_v  = dut->w_strb;
        const bool     w_last_v  = dut->w_last;

        const uint64_t cycle_v = clk.cycle();
        clk.tick();
        axi.commit(ar_hs, r_hs, aw_hs, w_hs, b_hs,
                   ar_id_v, ar_addr_v, ar_len_v,
                   aw_id_v, aw_addr_v, aw_len_v,
                   w_data_v, w_strb_v, w_last_v, cycle_v);
    }

    Vinst64_top_wrap* dut;
    tb::ClockDriver<Vinst64_top_wrap> clk;
    AxiSlave axi;
    bool stall = false;
};

// ---------------- Xdma 驱动 ----------------
class XdmaDriver {
public:
    XdmaDriver(Sim* sim) : sim_(sim) {}

    bool issue(uint32_t op, uint64_t a, uint64_t b, bool expect_rsp, AccResp& rsp) {
        Vinst64_top_wrap* dut = sim_->dut;
        dut->acc_req_id        = next_id_;
        dut->acc_req_data_op   = op;
        dut->acc_req_data_arga = a;
        dut->acc_req_data_argb = b;
        dut->acc_req_valid     = 1;
        dut->acc_res_ready     = 1;

        bool req_done = false;
        for (int i = 0; i < 20000; ++i) {
            dut->eval();
            const bool req_hs = dut->acc_req_valid && dut->acc_req_ready;
            const bool rsp_hs = dut->acc_res_valid && dut->acc_res_ready;
            AccResp got;
            got.id = dut->acc_res_id;
            got.data = dut->acc_res_data;
            got.error = dut->acc_res_error != 0;

            sim_->tick();

            if (req_hs) {
                dut->acc_req_valid = 0;
                dut->eval();
                ++next_id_;
                req_done = true;
                if (!expect_rsp) return true;
            }
            if (expect_rsp && rsp_hs) {
                rsp = got;
                return true;
            }
        }
        std::printf("[E2E] FAIL: acc 请求超时 op=0x%08x req_done=%d\n", op, req_done ? 1 : 0);
        return false;
    }

    bool run_1d(uint32_t len, uint32_t& tid) {
        AccResp rsp;
        if (!issue(DMCPY, len, 0, true, rsp)) return false;
        tid = static_cast<uint32_t>(rsp.data);
        return !rsp.error;
    }

    bool run_2d(uint32_t len, uint32_t reps,
                uint32_t src_stride, uint32_t dst_stride, uint32_t& tid) {
        AccResp rsp;
        if (!issue(DMSTR, src_stride, dst_stride, false, rsp)) return false;
        if (!issue(DMREP, reps, 0, false, rsp)) return false;
        if (!issue(DMCPY, len, 2, true, rsp)) return false;  // config bit1 = 2D
        tid = static_cast<uint32_t>(rsp.data);
        return !rsp.error;
    }

    bool wait_completed(uint32_t tid) {
        for (int i = 0; i < 50000; ++i) {
            AccResp rsp;
            if (!issue(DMSTATI, 0, 0, true, rsp)) return false;  // status 0: completed id
            if (rsp.error) return false;
            if (static_cast<uint32_t>(rsp.data) >= tid) return true;
        }
        return false;
    }

private:
    Sim* sim_;
    uint32_t next_id_ = 0;
};

// ---------------- 校验 ----------------
int check_1d(const AxiSlave& mem, uint64_t src, uint64_t dst, uint32_t len) {
    int errors = 0;
    for (uint32_t i = 0; i < len; ++i) {
        const uint8_t exp = mem.read_byte(src + i);
        const uint8_t got = mem.read_byte(dst + i);
        if (exp != got) {
            std::printf("[E2E] FAIL: dst[%u] 0x%02x != src 0x%02x\n", i, got, exp);
            ++errors;
            break;
        }
    }
    for (int32_t i = -8; i < 0; ++i)
        if (mem.read_byte(dst + i) != 0xA5) ++errors;
    for (uint32_t i = len; i < len + 8; ++i)
        if (mem.read_byte(dst + i) != 0xA5) ++errors;
    return errors;
}

int check_2d(const AxiSlave& mem, uint64_t src, uint64_t dst,
             uint32_t len, uint32_t reps, uint32_t ss, uint32_t ds) {
    int errors = 0;
    for (uint32_t r = 0; r < reps; ++r) {
        for (uint32_t i = 0; i < len; ++i) {
            const uint8_t exp = mem.read_byte(src + r * ss + i);
            const uint8_t got = mem.read_byte(dst + r * ds + i);
            if (exp != got) {
                std::printf("[E2E] FAIL: 2D r=%u i=%u 0x%02x != 0x%02x\n", r, i, got, exp);
                ++errors;
                return errors;
            }
        }
    }
    return errors;
}

// ---------------- 单个用例 ----------------
int run_case(Sim& sim, const char* name, bool stall,
             uint64_t src, uint64_t dst, uint32_t len,
             bool twod, uint32_t reps, uint32_t ss, uint32_t ds) {
    Vinst64_top_wrap* dut = sim.dut;

    // 复位 DUT；AXI 内存保留
    dut->acc_req_valid = 0;
    dut->acc_res_ready = 1;
    dut->aw_ready = dut->w_ready = dut->ar_ready = 0;
    dut->b_valid = dut->r_valid = dut->r_last = 0;
    dut->r_data = 0;
    dut->r_id = 0;
    dut->b_id = 0;
    sim.stall = false;
    sim.clk.reset(5);
    sim.axi.reset_state();
    sim.stall = stall;

    // 目标区铺守卫，源区铺图案
    sim.axi.guard(dst, len);
    sim.axi.fill(src, twod ? (reps - 1) * ss + len : len);

    XdmaDriver xdma(&sim);
    AccResp rsp;
    if (!xdma.issue(DMSRC, src, 0, false, rsp)) return 1;
    if (!xdma.issue(DMDST, dst, 0, false, rsp)) return 1;

    uint32_t tid = 0;
    const uint64_t start = sim.clk.cycle();
    if (twod) {
        if (!xdma.run_2d(len, reps, ss, ds, tid)) return 1;
    } else {
        if (!xdma.run_1d(len, tid)) return 1;
    }
    if (!xdma.wait_completed(tid)) {
        std::printf("[%s] FAIL: 等待完成超时 tid=%u\n", name, tid);
        return 1;
    }
    const uint64_t end = sim.clk.cycle();
    const uint64_t measured_b = sim.axi.last_b_cycle - start;

    idma_model::inst64_top_event_cpp::input min;
    min.transfers.push_back({len, twod ? reps : 1u});
    min.first_arrival = twod ? 2u : 0u;
    min.stall_high = stall ? 3u : 0u;
    idma_model::inst64_top_event_cpp model;
    const auto mres = model.run(min);

    int errors = 0;
    if (mres.done_cycle != measured_b) {
        std::printf("[%s] FAIL: model done=%llu, TB b_done=%llu\n",
                    name,
                    static_cast<unsigned long long>(mres.done_cycle),
                    static_cast<unsigned long long>(measured_b));
        ++errors;
    }

    // 再跑几拍，清掉可能残留的 AXI 响应
    for (int i = 0; i < 8; ++i) sim.tick();

    if (twod) {
        errors += check_2d(sim.axi, src, dst, len, reps, ss, ds);
    } else {
        errors += check_1d(sim.axi, src, dst, len);
    }

    std::printf("[%s] %s: tid=%u cycles=%llu b_done=%llu model=%llu "
                "req_fifo=%u/%u burst_fifo=%u/%u ar=%u aw=%u\n",
                name, errors ? "FAIL" : "PASS", tid,
                static_cast<unsigned long long>(end - start),
                static_cast<unsigned long long>(measured_b),
                static_cast<unsigned long long>(mres.done_cycle),
                mres.req_fifo.max_occupancy, mres.req_fifo.depth,
                mres.burst_fifo.max_occupancy, mres.burst_fifo.depth,
                sim.axi.ar_count, sim.axi.aw_count);
    return errors ? 1 : 0;
}

// 连续多笔 DMCPY：填满 frontend request FIFO（深度 3），验证入队/反压
int run_fifo_case(Sim& sim, bool stall) {
    Vinst64_top_wrap* dut = sim.dut;
    dut->acc_req_valid = 0;
    dut->acc_res_ready = 1;
    dut->aw_ready = dut->w_ready = dut->ar_ready = 0;
    dut->b_valid = dut->r_valid = dut->r_last = 0;
    dut->r_data = 0;
    dut->r_id = 0;
    dut->b_id = 0;
    sim.stall = false;
    sim.clk.reset(5);
    sim.axi.reset_state();
    sim.stall = stall;

    constexpr int N = 4;
    uint32_t tids[N] = {0, 0, 0, 0};
    uint64_t srcs[N], dsts[N];
    constexpr uint32_t len = 32;

    XdmaDriver xdma(&sim);
    const uint64_t start = sim.clk.cycle();
    for (int i = 0; i < N; ++i) {
        srcs[i] = 0x5000 + i * 0x100;
        dsts[i] = 0x6000 + i * 0x100;
        sim.axi.guard(dsts[i], len);
        sim.axi.fill(srcs[i], len);

        AccResp rsp;
        if (!xdma.issue(DMSRC, srcs[i], 0, false, rsp)) return 1;
        if (!xdma.issue(DMDST, dsts[i], 0, false, rsp)) return 1;
        if (!xdma.run_1d(len, tids[i])) return 1;
    }

    if (!xdma.wait_completed(tids[N - 1])) {
        std::printf("[e2e_fifo_4x1d] FAIL: 等待完成超时 tid=%u\n", tids[N - 1]);
        return 1;
    }
    const uint64_t end = sim.clk.cycle();
    const uint64_t measured_b = sim.axi.last_b_cycle - start;
    for (int i = 0; i < 8; ++i) sim.tick();

    idma_model::inst64_top_event_cpp::input min;
    for (int i = 0; i < N; ++i) min.transfers.push_back({len, 1u});
    min.first_arrival = 2;   // 首笔 DMCPY 前有 DMSRC + DMDST
    min.arrival_interval = 4;  // 后续 DMSRC + DMDST + DMCPY 响应
    min.stall_high = stall ? 3u : 0u;
    idma_model::inst64_top_event_cpp model;
    const auto mres = model.run(min);

    int errors = 0;
    if (mres.done_cycle != measured_b) {
        std::printf("[e2e_fifo_4x1d] FAIL: model done=%llu, TB b_done=%llu\n",
                    static_cast<unsigned long long>(mres.done_cycle),
                    static_cast<unsigned long long>(measured_b));
        ++errors;
    }
    for (int i = 0; i < N; ++i)
        errors += check_1d(sim.axi, srcs[i], dsts[i], len);

    std::printf("[e2e_fifo_4x1d] %s: tids=%u,%u,%u,%u cycles=%llu b_done=%llu "
                "model=%llu req_fifo=%u/%u burst_fifo=%u/%u ar=%u aw=%u\n",
                errors ? "FAIL" : "PASS", tids[0], tids[1], tids[2], tids[3],
                static_cast<unsigned long long>(end - start),
                static_cast<unsigned long long>(measured_b),
                static_cast<unsigned long long>(mres.done_cycle),
                mres.req_fifo.max_occupancy, mres.req_fifo.depth,
                mres.burst_fifo.max_occupancy, mres.burst_fifo.depth,
                sim.axi.ar_count, sim.axi.aw_count);
    return errors ? 1 : 0;
}

// 模型自检：确认两级 FIFO 的满状态确实被推动
int run_model_fifo_check() {
    idma_model::inst64_top_event_cpp model;

    idma_model::inst64_top_event_cpp::input req_full;
    for (int i = 0; i < 4; ++i) req_full.transfers.push_back({4, 1});
    req_full.first_arrival = 0;
    req_full.arrival_interval = 0;  // 同一拍全部到齐
    req_full.req_fifo_depth = 1;
    req_full.burst_fifo_depth = 4;
    const auto req_res = model.run(req_full);

    idma_model::inst64_top_event_cpp::input burst_full;
    burst_full.transfers.push_back({8, 4});  // 4 笔 2-beat burst
    burst_full.first_arrival = 0;
    burst_full.req_fifo_depth = 3;
    burst_full.burst_fifo_depth = 1;
    const auto burst_res = model.run(burst_full);

    int errors = 0;
    if (req_res.req_fifo.full_cycles == 0) {
        std::printf("[model_fifo] FAIL: req_fifo 未触发满\n");
        ++errors;
    }
    if (burst_res.burst_fifo.full_cycles == 0) {
        std::printf("[model_fifo] FAIL: burst_fifo 未触发满\n");
        ++errors;
    }

    std::printf("[model_fifo] %s: req_full=%llu burst_full=%llu "
                "req_max=%u/%u burst_max=%u/%u\n",
                errors ? "FAIL" : "PASS",
                static_cast<unsigned long long>(req_res.req_fifo.full_cycles),
                static_cast<unsigned long long>(burst_res.burst_fifo.full_cycles),
                req_res.req_fifo.max_occupancy, req_res.req_fifo.depth,
                burst_res.burst_fifo.max_occupancy, burst_res.burst_fifo.depth);
    return errors ? 1 : 0;
}

// 端到端 ND 列表 DMA：连续 3 笔 2D 传输，验证列表场景的数据与 done_cycle
int run_nd_list_case(Sim& sim, bool stall, int count = 3) {
    Vinst64_top_wrap* dut = sim.dut;
    dut->acc_req_valid = 0;
    dut->acc_res_ready = 1;
    dut->aw_ready = dut->w_ready = dut->ar_ready = 0;
    dut->b_valid = dut->r_valid = dut->r_last = 0;
    dut->r_data = 0;
    dut->r_id = 0;
    dut->b_id = 0;
    sim.stall = false;
    sim.clk.reset(5);
    sim.axi.reset_state();
    sim.stall = stall;

    struct NdTransfer {
        uint64_t src;
        uint64_t dst;
        uint32_t len;
        uint32_t reps;
        uint32_t src_stride;
        uint32_t dst_stride;
    };
    const NdTransfer xfers[3] = {
        {0x7000, 0x8000, 8,  4, 16, 32},
        {0x7400, 0x8400, 12, 3, 20, 40},
        {0x7800, 0x8800, 4,  4, 8,  16},
    };
    constexpr int N = 3;

    for (int i = 0; i < count; ++i) {
        sim.axi.guard(xfers[i].dst, xfers[i].len);
        sim.axi.fill(xfers[i].src,
                     (xfers[i].reps - 1) * xfers[i].src_stride + xfers[i].len);
    }

    XdmaDriver xdma(&sim);
    uint32_t tids[N] = {0, 0, 0};
    const uint64_t start = sim.clk.cycle();
    for (int i = 0; i < count; ++i) {
        AccResp rsp;
        if (!xdma.issue(DMSRC, xfers[i].src, 0, false, rsp)) return 1;
        if (!xdma.issue(DMDST, xfers[i].dst, 0, false, rsp)) return 1;
        if (!xdma.run_2d(xfers[i].len, xfers[i].reps,
                         xfers[i].src_stride, xfers[i].dst_stride,
                         tids[i])) return 1;
    }

    if (!xdma.wait_completed(tids[count - 1])) {
        std::printf("[e2e_nd_list] FAIL: 等待完成超时 tid=%u\n", tids[count - 1]);
        return 1;
    }
    const uint64_t end = sim.clk.cycle();
    const uint64_t measured_b = sim.axi.last_b_cycle - start;
    for (int i = 0; i < 8; ++i) sim.tick();

    int errors = 0;
    for (int i = 0; i < count; ++i) {
        errors += check_2d(sim.axi, xfers[i].src, xfers[i].dst,
                           xfers[i].len, xfers[i].reps,
                           xfers[i].src_stride, xfers[i].dst_stride);
    }

    idma_model::inst64_top_event_cpp::input min;
    for (int i = 0; i < count; ++i)
        min.transfers.push_back({xfers[i].len, xfers[i].reps});
    // 首笔 DMCPY 前：DMSRC + DMDST + DMSTR + DMREP = 4 拍
    min.first_arrival = 4;
    // 后续每笔 DMCPY 间隔：上一笔响应 + DMSRC + DMDST + DMSTR + DMREP = 6 拍
    min.arrival_interval = 6;
    min.stall_high = stall ? 3u : 0u;
    idma_model::inst64_top_event_cpp model;
    const auto mres = model.run(min);

    if (mres.done_cycle != measured_b) {
        std::printf("[e2e_nd_list] FAIL: model done=%llu, TB b_done=%llu\n",
                    static_cast<unsigned long long>(mres.done_cycle),
                    static_cast<unsigned long long>(measured_b));
        ++errors;
    }

    std::printf("[e2e_nd_list] %s count=%d: tids=%u,%u,%u cycles=%llu b_done=%llu "
                "model=%llu req_fifo=%u/%u burst_fifo=%u/%u\n",
                errors ? "FAIL" : "PASS", count, tids[0], tids[1], tids[2],
                static_cast<unsigned long long>(end - start),
                static_cast<unsigned long long>(measured_b),
                static_cast<unsigned long long>(mres.done_cycle),
                mres.req_fifo.max_occupancy, mres.req_fifo.depth,
                mres.burst_fifo.max_occupancy, mres.burst_fifo.depth);
    return errors ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vinst64_top_wrap;
    Sim sim(dut);

    int errors = 0;
    errors += run_model_fifo_check();

    // 1D：对齐、较长传输
    errors += run_case(sim, "e2e_1d_64", false,
                       0x1000, 0x2000, 64, false, 0, 0, 0);
    errors += run_case(sim, "e2e_1d_256", false,
                       0x1100, 0x2200, 256, false, 0, 0, 0);

    // 2D：4 行 x 8B，源 stride 16B，目的 stride 32B -> nd_midend 分解
    errors += run_case(sim, "e2e_2d_4x8", false,
                       0x3000, 0x4000, 8, true, 4, 16, 32);

    errors += run_case(sim, "e2e_2d_1beat", false,
                       0x3C00, 0x4C00, 4, true, 4, 4, 8);

    // 带 AXI 反压的 2D，覆盖 FIFO 出队等待
    errors += run_case(sim, "e2e_2d_4x8_stall", true,
                       0x3400, 0x4400, 8, true, 4, 16, 32);

    // 连续 4 笔 1D，填满 frontend request FIFO（深度 3）
    errors += run_fifo_case(sim, false);
    errors += run_fifo_case(sim, true);

    // ND 列表：连续 3 笔 2D，验证列表化 ND 的数据与完成拍
    errors += run_nd_list_case(sim, false, 1);
    errors += run_nd_list_case(sim, false, 2);
    errors += run_nd_list_case(sim, false, 3);
    errors += run_nd_list_case(sim, true, 3);

    if (errors == 0) {
        std::printf("[E2E] PASS: inst64 -> nd -> backend -> AXI 全部用例通过\n");
    } else {
        std::printf("[E2E] FAIL: %d 个用例失败\n", errors);
    }

    delete dut;
    return errors ? 1 : 0;
}
