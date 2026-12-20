#pragma once
// 对应 idma/src/frontend/desc64/idma_desc64_{reader,reshaper}.sv —— DMA 描述符译码（事务级模型）
// 功能 = 256-bit 描述符 → 1D 请求 + 下一描述符地址 + IRQ 标志：
//   {flags[31:0], length[31:0], next[63:0], src_addr[63:0], dest_addr[63:0]}
//   → req{length, src, dst, opt{axi_id=flags[23:16], src.burst=flags[2:1],
//     src.cache=flags[11:8], dst.burst=flags[4:3], dst.cache=flags[15:12],
//     decouple_aw=flags[6], decouple_rw=flags[5], reduce_len=flags[7]}}
// 译码组合于最后一个 R beat ⇒ LAT=0；取指/回写/APB 寄存器层属总线握手细节，
// 由顶层事件仿真器编排（本模型不建模 AXI 取指流水与描述符回写）。
// 链式遍历（next != 64'hFFFF... 为继续）由 walk_chain() 提供。
#include <cstdint>
#include <vector>

namespace idma_model {

inline constexpr uint64_t DESC64_LAST = 0xFFFFFFFFFFFFFFFFull;  // 链尾标记

template <int AddrWidth = 64>
class desc64_cpp {
public:
    static constexpr int LAT = 0;  // 译码组合于最后一个 R beat，同拍可见

    static_assert(AddrWidth == 64, "desc64 frontend requires 64-bit addresses");

    struct descriptor {
        uint32_t flags     = 0;
        uint32_t length    = 0;
        uint64_t next      = 0;
        uint64_t src_addr  = 0;
        uint64_t dest_addr = 0;
    };

    struct req {
        uint32_t length    = 0;
        uint64_t src_addr  = 0;
        uint64_t dst_addr  = 0;
        // opt（reshaper 实际赋值的字段）
        uint8_t  axi_id    = 0;
        uint8_t  src_burst = 0;
        uint8_t  src_cache = 0;
        uint8_t  dst_burst = 0;
        uint8_t  dst_cache = 0;
        bool     decouple_aw = false;
        bool     decouple_rw = false;
        uint8_t  src_reduce_len = 0;
        uint8_t  dst_reduce_len = 0;
    };

    struct out {
        req      r;
        uint64_t next_addr = 0;
        bool     do_irq    = false;
    };

    // 描述符译码：out 写入 req/next_addr/do_irq；返回 LAT
    int compute(const descriptor& d, out& o) const
    {
        o.r.length    = d.length;
        o.r.src_addr  = d.src_addr;
        o.r.dst_addr  = d.dest_addr;
        o.r.axi_id    = static_cast<uint8_t>((d.flags >> 16) & 0xff);
        o.r.src_burst = static_cast<uint8_t>((d.flags >> 1) & 0x3);
        o.r.src_cache = static_cast<uint8_t>((d.flags >> 8) & 0xf);
        o.r.dst_burst = static_cast<uint8_t>((d.flags >> 3) & 0x3);
        o.r.dst_cache = static_cast<uint8_t>((d.flags >> 12) & 0xf);
        o.r.decouple_aw = ((d.flags >> 6) & 1) != 0;
        o.r.decouple_rw = ((d.flags >> 5) & 1) != 0;
        o.r.src_reduce_len = static_cast<uint8_t>((d.flags >> 7) & 1);
        o.r.dst_reduce_len = o.r.src_reduce_len;
        o.next_addr = d.next;
        o.do_irq = (d.flags & 1) != 0;
        return LAT;
    }

    // 4 个 64-bit beat 组装描述符（reader 的 gen_64_data_path 拼接顺序）
    static descriptor from_beats(uint64_t b0, uint64_t b1, uint64_t b2, uint64_t b3)
    {
        descriptor d;
        d.flags     = static_cast<uint32_t>(b0 >> 32);
        d.length    = static_cast<uint32_t>(b0 & 0xffffffffull);
        d.next      = b1;
        d.src_addr  = b2;
        d.dest_addr = b3;
        return d;
    }

    // 链式遍历：从 start_addr 起按 next 走到 DESC64_LAST；mem 为地址 → 描述符查找表
    // 返回各描述符的译码输出（顺序 = 链序）
    template <typename Lookup>
    std::vector<out> walk_chain(uint64_t start_addr, const Lookup& mem) const
    {
        std::vector<out> seq;
        uint64_t addr = start_addr;
        while (addr != DESC64_LAST) {
            const descriptor d = mem(addr);
            out o{};
            compute(d, o);
            seq.push_back(o);
            addr = d.next;
        }
        return seq;
    }
};

} // namespace idma_model
