#pragma once
// 对应 idma/src/frontend/inst64/idma_inst64_events.sv —— 性能事件组合逻辑（事务级模型）
// 功能 = 把 AXI/OBI 通道握手与 busy 映射为 dma_events_t；纯组合，LAT=0。
// num_bytes_written 为 W 通道 strb 的 popcount，仅在 w_valid && w_ready 拍更新。
// OBI 事件由 EnableObi 控制；关闭时两路 OBI 事件恒 0。
#include <cstdint>

namespace idma_model {

template <int DataWidth = 32, bool EnableObi = true>
class inst64_events_cpp {
public:
    static_assert(DataWidth > 0 && (DataWidth % 8) == 0,
                  "DataWidth must be a positive multiple of 8");
    static constexpr int StrbWidth = DataWidth / 8;
    static_assert(StrbWidth <= 64, "StrbWidth > 64 is not supported");

    static constexpr int LAT = 0;  // 所有事件组合于输入

    struct inputs {
        bool     aw_valid = false;
        uint8_t  aw_len = 0;
        uint8_t  aw_size = 0;
        bool     ar_valid = false;
        uint8_t  ar_len = 0;
        uint8_t  ar_size = 0;
        bool     r_ready = false;
        bool     w_valid = false;
        uint64_t w_strb = 0;
        bool     b_ready = false;
        bool     aw_ready = false;
        bool     ar_ready = false;
        bool     r_valid = false;
        bool     w_ready = false;
        bool     b_valid = false;
        bool     obi_req = false;
        bool     obi_we = false;
        bool     obi_gnt = false;
        bool     busy = false;
    };

    struct outputs {
        uint32_t aw_valid = 0, aw_ready = 0, aw_done = 0, aw_stall = 0;
        uint32_t aw_len = 0, aw_size = 0;
        uint32_t ar_valid = 0, ar_ready = 0, ar_done = 0, ar_stall = 0;
        uint32_t ar_len = 0, ar_size = 0;
        uint32_t r_valid = 0, r_ready = 0, r_done = 0, r_bw = 0;
        uint32_t r_stall = 0, buf_r_stall = 0;
        uint32_t w_valid = 0, w_ready = 0, w_done = 0, w_stall = 0;
        uint32_t buf_w_stall = 0;
        uint32_t num_bytes_written = 0;
        uint32_t b_valid = 0, b_ready = 0, b_done = 0;
        uint32_t obi_wr_req = 0, obi_rd_req = 0;
        uint32_t dma_busy = 0;
    };

    int compute(const inputs& in, outputs& out) const
    {
        out = outputs{};

        // AW
        out.aw_valid = in.aw_valid ? 1u : 0u;
        out.aw_ready = in.aw_ready ? 1u : 0u;
        out.aw_done  = (in.aw_ready && in.aw_valid) ? 1u : 0u;
        out.aw_stall = (!in.aw_ready && in.aw_valid) ? 1u : 0u;
        if (in.aw_ready && in.aw_valid) {
            out.aw_len  = in.aw_len;
            out.aw_size = in.aw_size;
        }

        // AR
        out.ar_valid = in.ar_valid ? 1u : 0u;
        out.ar_ready = in.ar_ready ? 1u : 0u;
        out.ar_done  = (in.ar_ready && in.ar_valid) ? 1u : 0u;
        out.ar_stall = (!in.ar_ready && in.ar_valid) ? 1u : 0u;
        if (in.ar_ready && in.ar_valid) {
            out.ar_len  = in.ar_len;
            out.ar_size = in.ar_size;
        }

        // R
        out.r_valid = in.r_valid ? 1u : 0u;
        out.r_ready = in.r_ready ? 1u : 0u;
        out.r_done  = (in.r_ready && in.r_valid) ? 1u : 0u;
        out.r_bw    = (in.r_ready && in.r_valid) ? 1u : 0u;
        out.r_stall = (in.r_ready && !in.r_valid) ? 1u : 0u;
        out.buf_r_stall = (!in.r_ready && in.r_valid) ? 1u : 0u;

        // W
        out.w_valid = in.w_valid ? 1u : 0u;
        out.w_ready = in.w_ready ? 1u : 0u;
        out.w_done  = (in.w_ready && in.w_valid) ? 1u : 0u;
        out.w_stall = (!in.w_ready && in.w_valid) ? 1u : 0u;
        out.buf_w_stall = (in.w_ready && !in.w_valid) ? 1u : 0u;
        if (in.w_ready && in.w_valid)
            out.num_bytes_written = popcount(in.w_strb & strb_mask()) & num_mask();

        // B
        out.b_valid = in.b_valid ? 1u : 0u;
        out.b_ready = in.b_ready ? 1u : 0u;
        out.b_done  = (in.b_ready && in.b_valid) ? 1u : 0u;

        // OBI
        if constexpr (EnableObi) {
            out.obi_wr_req = (in.obi_req && in.obi_gnt && in.obi_we) ? 1u : 0u;
            out.obi_rd_req = (in.obi_req && in.obi_gnt && !in.obi_we) ? 1u : 0u;
        }

        out.dma_busy = in.busy ? 1u : 0u;
        return LAT;
    }

private:
    static constexpr int ceil_log2(uint32_t v)
    {
        int r = 0;
        uint32_t x = 1;
        while (x < v) {
            x <<= 1;
            ++r;
        }
        return r;
    }

    // dma_events_t.num_bytes_written 的位宽 = $clog2(StrbWidth) + 1
    static constexpr uint32_t num_mask()
    {
        return (uint32_t{1} << (ceil_log2(StrbWidth) + 1)) - 1u;
    }

    static constexpr uint64_t strb_mask()
    {
        if constexpr (StrbWidth >= 64)
            return ~uint64_t{0};
        else
            return (uint64_t{1} << StrbWidth) - 1u;
    }

    static uint32_t popcount(uint64_t v)
    {
        uint32_t n = 0;
        for (int i = 0; i < StrbWidth; ++i)
            n += static_cast<uint32_t>((v >> i) & 1u);
        return n;
    }
};

} // namespace idma_model
