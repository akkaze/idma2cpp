// 对拍：idma_desc64_reader（DMA 描述符译码，LAT=0）
// 每个描述符 4 个 R beat（beat0={flags,length}、beat1=next、beat2=src、beat3(last)=dest），
// 译码组合于最后 beat 同拍可见；do_irq/next_addr 在中间 beat 各自 valid 拍锁存
#include "Vdesc64_reader_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <tuple>
#include <vector>
#include "frontend/desc64/desc64_cpp.h"
#include "tb_env.h"

using Dec = std::tuple<uint32_t, uint32_t, uint32_t, uint32_t,
                       uint32_t, uint32_t, uint32_t, uint32_t,
                       uint32_t, uint32_t, uint32_t,
                       uint64_t, uint32_t>;
//                     length  src_lo  src_hi* dst_lo  dst_hi* id sb sc db dc daw drw red next(64) irq
// 注：src/dst 为 64 位，拆高低两段传输（元组统一 uint32，地址合并后取 32 位示例值）

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vdesc64_reader_wrap;
    idma_model::desc64_cpp<64> model;
    tb::Scoreboard<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                   uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint64_t,
                   uint32_t> sb("desc64_reader");
    tb::ClockDriver<Vdesc64_reader_wrap> clk(dut);
    clk.reset(5);

    // 描述符链（flags 变化覆盖 irq/burst/cache/decouple/reduce_len 各字段）
    std::vector<idma_model::desc64_cpp<64>::descriptor> descs = {
        {0x0000'0143u, 1024, 0x2000, 0x0000'0000'1000'0000ull, 0x0000'0000'3000'0000ull},
        {0x0000'0021u, 256, 0x2400, 0x0000'0000'1000'1000ull, 0x0000'0000'3000'1000ull},
        {0x0000'0B6Fu, 4096, 0x2800, 0x0000'0000'1000'2000ull, 0x0000'0000'3000'2000ull},
        {0x0000'0082u, 64, 0x2C00, 0x0000'0000'1000'3000ull, 0x0000'0000'3000'3000ull},
        {0x0000'0D05u, 512, idma_model::DESC64_LAST, 0x0000'0000'1000'4000ull, 0x0000'0000'3000'4000ull},
    };

    int cycle = 5;
    for (const auto& d : descs) {
        idma_model::desc64_cpp<64>::out o{};
        const int lat = model.compute(d, o);
        (void)lat;

        const uint64_t b0 = (static_cast<uint64_t>(d.flags) << 32) | d.length;
        const uint64_t beats[4] = {b0, d.next, d.src_addr, d.dest_addr};
        const bool last_beats[4] = {false, false, false, true};

        // 期望在最后 beat 拍（issue）推入，LAT=0 同拍校验
        const int t_req = cycle + 3;

        uint32_t latch_irq = 0, latch_next_vld = 0;
        uint64_t latch_next = 0;
        for (int i = 0; i < 4; ++i) {
            dut->r_data = beats[i];
            dut->r_last = last_beats[i] ? 1 : 0;
            dut->r_valid = 1;
            dut->req_ready = 1;
            dut->eval();
            if (dut->do_irq_valid) latch_irq = dut->do_irq;
            if (dut->next_valid) { latch_next = dut->next_addr; latch_next_vld = 1; }
            if (i == 3) {
                sb.push_expected(Dec{dut->req_length,
                                     static_cast<uint32_t>(dut->req_src_addr & 0xffffffffull),
                                     static_cast<uint32_t>(dut->req_dst_addr & 0xffffffffull),
                                     dut->req_axi_id, dut->req_src_burst, dut->req_src_cache,
                                     dut->req_dst_burst, dut->req_dst_cache,
                                     dut->req_decouple_aw, dut->req_decouple_rw,
                                     dut->req_reduce_len, dut->next_addr, dut->do_irq},
                                 lat, t_req);
                sb.check(Dec{o.r.length,
                             static_cast<uint32_t>(o.r.src_addr & 0xffffffffull),
                             static_cast<uint32_t>(o.r.dst_addr & 0xffffffffull),
                             o.r.axi_id, o.r.src_burst, o.r.src_cache,
                             o.r.dst_burst, o.r.dst_cache,
                             o.r.decouple_aw ? 1u : 0u, o.r.decouple_rw ? 1u : 0u,
                             o.r.src_reduce_len, o.next_addr,
                             o.do_irq ? 1u : 0u}, t_req);
                // 中间拍锁存值与模型一致性
                if (latch_irq != (o.do_irq ? 1u : 0u)) {
                    std::printf("[desc64] FAIL: do_irq 锁存 %u != 模型 %u\n",
                                latch_irq, o.do_irq ? 1u : 0u);
                }
                if (latch_next != o.next_addr) {
                    std::printf("[desc64] FAIL: next_addr 锁存 %llx != 模型 %llx\n",
                                (unsigned long long)latch_next,
                                (unsigned long long)o.next_addr);
                }
            }
            clk.tick();
            ++cycle;
        }
    }

    const int rc = sb.finish();
    delete dut;
    return rc;
}
