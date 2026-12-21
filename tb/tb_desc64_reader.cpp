// 对拍：idma_desc64_reader（DMA 描述符译码，LAT=0）
// 每个描述符 4 个 R beat（beat0={flags,length}、beat1=next、beat2=src、beat3(last)=dest），
// 译码组合于最后 beat 同拍可见；do_irq/next_addr 在中间 beat 各自 valid 拍可见。
// 期望来自 C++ 模型；src/dst/next 全 64 位比较，并检查 dst_reduce_len。
#include "Vdesc64_reader_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <tuple>
#include <vector>
#include "frontend/desc64/desc64_cpp.h"
#include "tb_env.h"

using Dec = std::tuple<uint32_t, uint64_t, uint64_t,
                       uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                       uint32_t, uint32_t, uint32_t, uint32_t,
                       uint64_t, uint32_t>;
//                     length  src(64)  dst(64)  id sb sc db dc daw drw srl drl next(64) irq

static Dec pack_model(const idma_model::desc64_cpp<64>::out& o) {
    return Dec{o.r.length,
               o.r.src_addr, o.r.dst_addr,
               o.r.axi_id, o.r.src_burst, o.r.src_cache,
               o.r.dst_burst, o.r.dst_cache,
               o.r.decouple_aw ? 1u : 0u,
               o.r.decouple_rw ? 1u : 0u,
               o.r.src_reduce_len, o.r.dst_reduce_len,
               o.next_addr, o.do_irq ? 1u : 0u};
}

static Dec pack_dut(const Vdesc64_reader_wrap* dut) {
    return Dec{static_cast<uint32_t>(dut->req_length),
               static_cast<uint64_t>(dut->req_src_addr),
               static_cast<uint64_t>(dut->req_dst_addr),
               static_cast<uint32_t>(dut->req_axi_id),
               static_cast<uint32_t>(dut->req_src_burst),
               static_cast<uint32_t>(dut->req_src_cache),
               static_cast<uint32_t>(dut->req_dst_burst),
               static_cast<uint32_t>(dut->req_dst_cache),
               static_cast<uint32_t>(dut->req_decouple_aw),
               static_cast<uint32_t>(dut->req_decouple_rw),
               static_cast<uint32_t>(dut->req_reduce_len),
               static_cast<uint32_t>(dut->req_dst_reduce_len),
               static_cast<uint64_t>(dut->next_addr),
               static_cast<uint32_t>(dut->do_irq)};
}

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vdesc64_reader_wrap;
    idma_model::desc64_cpp<64> model;
    tb::Scoreboard<uint32_t, uint64_t, uint64_t,
                   uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                   uint32_t, uint32_t, uint32_t, uint32_t,
                   uint64_t, uint32_t> sb("desc64_reader");
    tb::ClockDriver<Vdesc64_reader_wrap> clk(dut);
    clk.reset(5);

    auto drv = tb::MakeDriver([&](uint64_t data, bool last, bool valid, bool ready) {
        dut->r_data    = data;
        dut->r_last    = last ? 1 : 0;
        dut->r_valid   = valid ? 1 : 0;
        dut->req_ready = ready ? 1 : 0;
        dut->eval();
    });
    auto mon = tb::MakeMonitor([&] { return pack_dut(dut); });

    // 描述符链（flags 覆盖 irq/burst/cache/decouple/reduce_len；地址高位非零）
    std::vector<idma_model::desc64_cpp<64>::descriptor> descs = {
        {0x0000'0143u, 1024, 0x0000'0001'0000'2000ull,
         0x0000'1234'1000'0000ull, 0x0000'5678'3000'0000ull},
        {0x0000'0021u, 256, 0x0000'0001'0000'2400ull,
         0x0000'1234'1000'1000ull, 0x0000'5678'3000'1000ull},
        {0x0000'0B6Fu, 4096, 0x0000'0001'0000'2800ull,
         0x0000'1234'1000'2000ull, 0x0000'5678'3000'2000ull},
        {0x0000'0082u, 64, 0x0000'0001'0000'2C00ull,
         0x0000'1234'1000'3000ull, 0x0000'5678'3000'3000ull},
        {0x0000'0D05u, 512, idma_model::DESC64_LAST,
         0x0000'1234'1000'4000ull, 0x0000'5678'3000'4000ull},
    };

    uint64_t cycle = 5;
    int errors = 0;
    auto expect = [&](bool cond, const char* what) {
        if (!cond) {
            std::printf("[desc64] FAIL @%llu: %s\n",
                        (unsigned long long)cycle, what);
            ++errors;
        }
    };

    for (const auto& d : descs) {
        idma_model::desc64_cpp<64>::out o{};
        const int lat = model.compute(d, o);

        const uint64_t b0 = (static_cast<uint64_t>(d.flags) << 32) | d.length;
        const uint64_t beats[4] = {b0, d.next, d.src_addr, d.dest_addr};

        // beat0：只写入 flags/length，不应产生任何 valid
        drv.drive(beats[0], false, true, true);
        expect(!dut->do_irq_valid, "beat0 do_irq_valid 应为 0");
        expect(!dut->next_valid,   "beat0 next_valid 应为 0");
        expect(!dut->req_valid,    "beat0 req_valid 应为 0");
        clk.tick(); ++cycle;

        // beat1：next 字段写入，do_irq 在 counter==1 拍可见
        drv.drive(beats[1], false, true, true);
        expect(dut->do_irq_valid, "beat1 do_irq_valid 应为 1");
        expect(dut->do_irq == (o.do_irq ? 1 : 0),
               "beat1 do_irq 与模型不符");
        expect(!dut->next_valid, "beat1 next_valid 应为 0");
        clk.tick(); ++cycle;

        // beat2：src 字段写入，next_addr 在 counter==2 拍可见
        drv.drive(beats[2], false, true, true);
        expect(dut->next_valid, "beat2 next_valid 应为 1");
        expect(dut->next_addr == o.next_addr,
               "beat2 next_addr 与模型不符");
        expect(!dut->do_irq_valid, "beat2 do_irq_valid 应为 0");
        clk.tick(); ++cycle;

        // beat3：last beat，译码结果同拍可见
        drv.drive(beats[3], true, true, true);
        expect(dut->req_valid,     "beat3 req_valid 应为 1");
        expect(!dut->do_irq_valid, "beat3 do_irq_valid 应为 0");
        expect(!dut->next_valid,   "beat3 next_valid 应为 0");

        sb.push_expected(pack_model(o), lat, cycle);
        if (auto out = mon.sample_if(true))
            sb.check(*out, cycle);
        clk.tick(); ++cycle;
    }

    const int sb_rc = sb.finish();
    if (errors != 0)
        std::printf("[desc64] FAIL: %d 处中间拍/valid 检查错误\n", errors);
    delete dut;
    return (errors != 0 || sb_rc != 0) ? 1 : 0;
}
