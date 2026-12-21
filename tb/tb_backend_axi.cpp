// 生成型 backend（rw_axi）端到端对拍：多组 1D 拷贝激励。
//
// 三个组件：
//   AxiSlaveDriver  —— 扮演 AXI 从端：应答 AR/R、AW/W/B，读写一块字节内存
//   RspMonitor      —— 在 rsp_valid && rsp_ready 拍采集 1D 响应
//   CopyScoreboard  —— 核对目标内存等于源数据、字节计数、响应字段、守卫区
//
// 覆盖：4 字节对齐 / 源非对齐 / 目的非对齐 / 双端非对齐 / 跨 4KB 页 /
//       跨页 + 非对齐。backend 没有常数 latency（驻留时间随请求长度变化），
// 因此不套 tb::Scoreboard 的 latency 契约，改为按“拷贝语义”做数据完整性判定。
#include "Vbackend_axi_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <vector>
#include "tb_env.h"

namespace {

constexpr uint32_t MEM_BYTES  = 1u << 16;
constexpr uint32_t GUARD_TAIL = 16;

struct Case {
    const char* name;
    uint32_t    src;
    uint32_t    dst;
    uint32_t    len;  // 字节
};

// 源/目的区间互不重叠；跨页用例分别跨越 0x2000 / 0x3000 页边界
const Case kCases[] = {
    {"aligned",            0x1000, 0x2000, 64   },
    {"src_unaligned",      0x1002, 0x2000, 64   },
    {"dst_unaligned",      0x1000, 0x2002, 64   },
    {"both_unaligned",     0x1001, 0x2003, 66   },
    {"cross_page",         0x1F00, 0x2F00, 0x300},
    {"cross_page_unalign", 0x1FFE, 0x2FFE, 0x204},
};

uint32_t al_down(uint32_t a) { return a & ~3u; }
uint32_t al_up(uint32_t a)   { return (a + 3u) & ~3u; }

// ---------------- Driver：AXI 从端 + 内存 ----------------
class AxiSlaveDriver {
public:
    // 读通道
    bool     r_active = false;
    uint32_t r_addr   = 0;
    uint16_t r_remain = 0;

    // 写通道
    bool     aw_busy   = false;
    bool     b_pending = false;
    uint32_t aw_addr   = 0;
    uint32_t w_off     = 0;

    // 统计
    uint32_t ar_count = 0, aw_count = 0;
    uint32_t rd_beats = 0, wr_beats = 0;
    uint32_t rd_bytes = 0, wr_bytes = 0;
    int      bad_size = 0;  // size != 4 字节时置位

    std::vector<uint8_t> mem = std::vector<uint8_t>(MEM_BYTES, 0);

    void reset_state() {
        r_active = false; r_addr = 0; r_remain = 0;
        aw_busy = false; b_pending = false; aw_addr = 0; w_off = 0;
        ar_count = aw_count = rd_beats = wr_beats = 0;
        rd_bytes = wr_bytes = 0;
        bad_size = 0;
    }

    uint32_t rd32(uint32_t a) const {
        a &= (MEM_BYTES - 1);
        return static_cast<uint32_t>(mem[a]) |
               (static_cast<uint32_t>(mem[a + 1]) << 8) |
               (static_cast<uint32_t>(mem[a + 2]) << 16) |
               (static_cast<uint32_t>(mem[a + 3]) << 24);
    }

    void wr32(uint32_t a, uint32_t d, uint8_t strb) {
        a &= (MEM_BYTES - 1);
        for (int i = 0; i < 4; ++i) {
            if ((strb >> i) & 1u) mem[a + i] = static_cast<uint8_t>(d >> (8 * i));
        }
    }

    // 从当前状态生成组合输出（ready 与 R/B 通道）
    void drive(Vbackend_axi_wrap* d) const {
        d->ar_ready = r_active ? 0 : 1;
        d->aw_ready = aw_busy ? 0 : 1;
        d->w_ready  = (aw_busy && !b_pending) ? 1 : 0;

        d->r_valid = r_active ? 1 : 0;
        d->r_data  = r_active ? rd32(r_addr) : 0;
        d->r_resp  = 0;
        d->r_last  = (r_active && r_remain == 1) ? 1 : 0;
        d->r_id    = 0;

        d->b_valid = b_pending ? 1 : 0;
        d->b_resp  = 0;
        d->b_id    = 0;
    }

    // 本拍握手在上升沿生效，据此推进从端寄存器
    void commit(bool ar_hs, bool r_hs, bool aw_hs, bool w_hs, bool b_hs,
                uint32_t ar_addr_v, uint8_t ar_len_v, uint8_t ar_size_v,
                uint32_t aw_addr_v, uint8_t aw_len_v, uint8_t aw_size_v,
                uint32_t w_data_v, uint8_t w_strb_v, bool w_last_v) {
        if (ar_hs) {
            if (ar_size_v != 2) ++bad_size;  // DataWidth=32 -> size=2
            r_active = true;
            r_addr   = ar_addr_v;
            r_remain = static_cast<uint16_t>(ar_len_v) + 1;
            ++ar_count;
        }
        if (r_hs && r_active) {
            r_addr += 4;
            --r_remain;
            ++rd_beats;
            rd_bytes += 4;
            if (r_remain == 0) r_active = false;
        }
        if (aw_hs) {
            if (aw_size_v != 2) ++bad_size;
            aw_busy = true;
            aw_addr = aw_addr_v;
            w_off   = 0;
            ++aw_count;
        }
        if (w_hs && aw_busy) {
            wr32(aw_addr + w_off, w_data_v, w_strb_v);
            w_off += 4;
            ++wr_beats;
            // 按 strb 统计真正落盘的字节：非对齐目的地址会整字写但掩掉无效字节
            wr_bytes += static_cast<uint32_t>(__builtin_popcount(w_strb_v));
            if (w_last_v) { aw_busy = false; b_pending = true; }
        }
        if (b_hs) b_pending = false;
    }
};

// ---------------- Monitor：1D 响应 ----------------
class RspMonitor {
public:
    bool     done       = false;
    uint64_t resp_cycle = 0;
    uint32_t cause      = 0;
    uint32_t error      = 0;
    uint32_t last       = 0;

    void reset() { done = false; resp_cycle = 0; cause = error = last = 0; }

    void sample(uint64_t cycle, bool hs, uint32_t cause_v, uint32_t error_v, uint32_t last_v) {
        if (!hs || done) return;
        done       = true;
        resp_cycle = cycle;
        cause      = cause_v;
        error      = error_v;
        last       = last_v;
    }
};

// ---------------- Scoreboard：拷贝语义 ----------------
class CopyScoreboard {
public:
    explicit CopyScoreboard(const char* name) : name_(name) {}

    // 每个用例的检查；返回该用例的错误数
    int check(const Case& c, bool req_done, const RspMonitor& mon,
              const AxiSlaveDriver& slv, const std::vector<uint8_t>& snap) const {
        int errors = 0;
        auto fail = [&](const char* what) {
            std::printf("[%s/%s] FAIL: %s\n", name_, c.name, what);
            ++errors;
        };

        if (!req_done)                fail("1D 请求未完成握手");
        if (!mon.done)                fail("未收到 1D 响应");
        if (mon.error != 0)           fail("rsp_error 应为 0");
        if (mon.cause != 0)           fail("rsp_cause 应为 OKAY(0)");
        if (mon.last != 1)            fail("rsp_last 应为 1（req_last=1）");
        if (slv.bad_size != 0)        fail("AXI size 应为 2（4 字节）");
        // 读按整字突发：非对齐时会多读首尾字节，但不应超过一个字
        if (slv.rd_bytes < c.len)      fail("读入字节数不足请求长度");
        if (slv.rd_bytes >= c.len + 8) fail("读入字节数超出请求长度一个字以上");
        if (slv.wr_bytes != c.len)     fail("写入字节数（按 strb）不等于请求长度");

        // 目标区内容
        for (uint32_t i = 0; i < c.len; ++i) {
            if (slv.mem[c.dst + i] != snap[i]) {
                std::printf("[%s/%s] FAIL: dst[%u]=0x%02x 期望 0x%02x\n",
                            name_, c.name, i, slv.mem[c.dst + i], snap[i]);
                ++errors;
                break;
            }
        }

        // 目标区两侧守卫：不能被越界写
        const uint32_t lo = (c.dst >= 4) ? c.dst - 4 : 0;
        uint32_t       hi = al_up(c.dst + c.len) + GUARD_TAIL;
        if (hi > MEM_BYTES) hi = MEM_BYTES;
        for (uint32_t a = lo; a < hi; ++a) {
            const bool in_range = (a >= c.dst) && (a < c.dst + c.len);
            if (!in_range && slv.mem[a] != 0x5A) {
                std::printf("[%s/%s] FAIL: 越界写入 dst%+d\n",
                            name_, c.name, static_cast<int>(a) - static_cast<int>(c.dst));
                ++errors;
                break;
            }
        }

        // 源区必须保持原样（只读）
        for (uint32_t i = 0; i < c.len; ++i) {
            if (slv.mem[c.src + i] != snap[i]) {
                std::printf("[%s/%s] FAIL: 源区被改写 src[%u]\n", name_, c.name, i);
                ++errors;
                break;
            }
        }
        return errors;
    }

private:
    const char* name_;
};

// 单个用例：复位、铺内存、发请求、跑到响应、检查
int run_case(Vbackend_axi_wrap* dut, tb::ClockDriver<Vbackend_axi_wrap>& clk,
             AxiSlaveDriver& slave, RspMonitor& mon, const CopyScoreboard& sb,
             const Case& c) {
    // 复位
    dut->req_valid = 0;
    dut->rsp_ready = 1;
    clk.reset(5);

    // 铺内存：整片铺图案，再拷出源快照，最后把目标窗口（含两侧守卫）置 0x5A
    for (uint32_t i = 0; i < MEM_BYTES; ++i) {
        slave.mem[i] = static_cast<uint8_t>((i * 37u + 11u) & 0xFFu);
    }
    std::vector<uint8_t> snap(c.len);
    for (uint32_t i = 0; i < c.len; ++i) snap[i] = slave.mem[c.src + i];

    const uint32_t lo = (c.dst >= 4) ? c.dst - 4 : 0;
    uint32_t       hi = al_up(c.dst + c.len) + GUARD_TAIL;
    if (hi > MEM_BYTES) hi = MEM_BYTES;
    for (uint32_t a = lo; a < hi; ++a) slave.mem[a] = 0x5A;

    slave.reset_state();
    mon.reset();

    // 请求激励
    dut->req_length   = c.len;
    dut->req_src_addr = c.src;
    dut->req_dst_addr = c.dst;
    dut->req_last     = 1;
    dut->req_valid    = 1;

    bool     req_done = false;
    bool     finished = false;
    const uint64_t max_cycles = 50000;

    for (uint64_t cycle = 0; cycle < max_cycles && !finished; ++cycle) {
        // 1) 由从端当前状态生成组合输出
        slave.drive(dut);
        dut->eval();

        // 2) 采样本拍握手与载荷（均在上升沿之前）
        const bool req_hs = dut->req_valid && dut->req_ready;
        const bool ar_hs  = dut->ar_valid  && dut->ar_ready;
        const bool r_hs   = dut->r_valid   && dut->r_ready;
        const bool aw_hs  = dut->aw_valid  && dut->aw_ready;
        const bool w_hs   = dut->w_valid   && dut->w_ready;
        const bool b_hs   = dut->b_valid   && dut->b_ready;
        const bool rsp_hs = dut->rsp_valid && dut->rsp_ready;

        const uint32_t ar_addr_v = dut->ar_addr;
        const uint8_t  ar_len_v  = dut->ar_len;
        const uint8_t  ar_size_v = dut->ar_size;
        const uint32_t aw_addr_v = dut->aw_addr;
        const uint8_t  aw_len_v  = dut->aw_len;
        const uint8_t  aw_size_v = dut->aw_size;
        const uint32_t w_data_v  = dut->w_data;
        const uint8_t  w_strb_v  = dut->w_strb;
        const bool     w_last_v  = dut->w_last;
        const uint32_t rsp_cause_v = dut->rsp_cause;
        const uint32_t rsp_error_v = dut->rsp_error;
        const uint32_t rsp_last_v  = dut->rsp_last;

        // 3) 推进时钟（上升沿提交握手）
        clk.tick();

        // 4) 从端寄存器与请求/响应簿记跟随本拍
        slave.commit(ar_hs, r_hs, aw_hs, w_hs, b_hs,
                     ar_addr_v, ar_len_v, ar_size_v,
                     aw_addr_v, aw_len_v, aw_size_v,
                     w_data_v, w_strb_v, w_last_v);

        if (req_hs && !req_done) {
            req_done = true;
            dut->req_valid = 0;  // 单笔请求，握手后撤销
        }
        mon.sample(cycle, rsp_hs, rsp_cause_v, rsp_error_v, rsp_last_v);
        finished = mon.done;
    }

    const int errors = sb.check(c, req_done, mon, slave, snap);
    if (errors == 0) {
        std::printf("[%s] PASS: len=0x%x src=0x%04x dst=0x%04x "
                    "ar=%u aw=%u rd=%uB wr=%uB resp=@%llu\n",
                    c.name, c.len, c.src, c.dst,
                    slave.ar_count, slave.aw_count, slave.rd_bytes, slave.wr_bytes,
                    static_cast<unsigned long long>(mon.resp_cycle));
    } else if (!finished) {
        std::printf("[%s] FAIL: 激励超时\n", c.name);
        return errors + 1;
    }
    return errors;
}

} // namespace

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vbackend_axi_wrap;
    tb::ClockDriver<Vbackend_axi_wrap> clk(dut);
    AxiSlaveDriver slave;
    RspMonitor     mon;
    CopyScoreboard sb("backend_axi_copy");

    int total_errors = 0;
    int failed_cases = 0;
    const int n = static_cast<int>(sizeof(kCases) / sizeof(kCases[0]));
    for (int i = 0; i < n; ++i) {
        const int e = run_case(dut, clk, slave, mon, sb, kCases[i]);
        total_errors += e;
        if (e != 0) ++failed_cases;
    }

    if (failed_cases > 0) {
        std::printf("[backend_axi_copy] FAIL: %d/%d 用例失败，%d 处错误\n",
                    failed_cases, n, total_errors);
        delete dut;
        return 1;
    }
    std::printf("[backend_axi_copy] PASS: %d/%d 用例全部一致（功能 + 计数 + 守卫）\n",
                n, n);
    delete dut;
    return 0;
}
