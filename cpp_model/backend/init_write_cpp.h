#pragma once
// 对应 idma/src/backend/idma_init_write.sv
// 纯组合：根据 buffer 有效位、写 mask 和写响应握手，生成 INIT 写请求与 buffer 弹出。
// LAT = 0。
#include <cstdint>

namespace idma_model {

class init_write_cpp {
public:
    static constexpr int LAT = 0;
    static constexpr int StrbWidth = 16;

    struct inputs {
        uint32_t w_dp_offset;
        uint32_t w_dp_tailer;
        bool     w_dp_valid;
        bool     w_dp_ready;
        bool     dp_poison;

        bool     write_meta_valid;
        uint32_t write_meta_cfg;
        uint32_t write_meta_id;
        uint64_t write_meta_term_lo;
        uint64_t write_meta_term_hi;
        uint16_t write_meta_strb;

        bool     write_rsp_req_ready;
        bool     write_rsp_rsp_valid;

        uint64_t buffer_out_lo;
        uint64_t buffer_out_hi;
        uint16_t buffer_out_valid;
    };

    struct outputs {
        uint32_t w_dp_ready;
        uint32_t w_dp_valid;
        uint32_t w_dp_rsp;

        uint32_t write_meta_ready;
        uint32_t write_req_valid;
        uint32_t write_req_cfg;
        uint32_t write_req_id;
        uint64_t write_req_term_lo;
        uint64_t write_req_term_hi;
        uint16_t write_req_strb;
        uint32_t write_req_rsp_ready;

        uint32_t w_chan_valid;
        uint32_t w_chan_ready;
        uint32_t w_chan_first;

        uint16_t buffer_out_ready;
        uint16_t buffer_out_offer;
        uint16_t buffer_out_consumed;
    };

    int compute(const inputs& i, outputs& o) const
    {
        // mask_out = ('1 << offset) &
        //   ((tailer != 0) ? ('1 >> (StrbWidth - tailer)) : '1)
        const uint16_t low_mask = (uint16_t)(0xFFFFu << (i.w_dp_offset & 0xFu));
        const uint16_t tail_mask = (i.w_dp_tailer != 0)
            ? (uint16_t)(0xFFFFu >> ((StrbWidth - i.w_dp_tailer) & 0x1Fu))
            : (uint16_t)0xFFFFu;
        const uint16_t mask_out = low_mask & tail_mask;

        // 所有需要的 lane 都在 buffer 中，且 buffer 非空
        const bool ready_to_write =
            i.write_meta_valid && i.w_dp_valid &&
            ((i.buffer_out_valid & mask_out) == mask_out) &&
            (i.buffer_out_valid != 0);

        const bool write_happening = ready_to_write && i.write_rsp_req_ready;

        o.buffer_out_ready    = write_happening ? mask_out : (uint16_t)0;
        o.buffer_out_offer    = (i.write_meta_valid && i.w_dp_valid)
                                    ? mask_out : (uint16_t)0;
        o.buffer_out_consumed = o.buffer_out_ready;

        o.write_req_valid = ready_to_write ? 1u : 0u;
        o.write_req_cfg   = i.write_meta_cfg;
        o.write_req_id    = i.write_meta_id;

        // 默认 term/strb 为 0；只有真正写且未 poison 时输出数据与 strobe
        uint64_t term_lo = 0, term_hi = 0;
        uint16_t strb = 0;
        if (ready_to_write && !i.dp_poison) {
            for (int b = 0; b < StrbWidth; ++b) {
                if ((mask_out >> b) & 1u) {
                    const uint8_t byte = (b < 8)
                        ? (uint8_t)((i.buffer_out_lo >> (b * 8)) & 0xFFu)
                        : (uint8_t)((i.buffer_out_hi >> ((b - 8) * 8)) & 0xFFu);
                    if (b < 8)
                        term_lo |= (uint64_t)byte << (b * 8);
                    else
                        term_hi |= (uint64_t)byte << ((b - 8) * 8);
                }
            }
            strb = mask_out;
        }
        o.write_req_term_lo = term_lo;
        o.write_req_term_hi = term_hi;
        o.write_req_strb    = strb;

        o.w_dp_ready        = write_happening ? 1u : 0u;
        o.write_meta_ready  = write_happening ? 1u : 0u;
        o.w_dp_valid        = i.write_rsp_rsp_valid ? 1u : 0u;
        o.w_dp_rsp          = 0u;
        o.write_req_rsp_ready = i.w_dp_ready ? 1u : 0u;

        o.w_chan_valid = o.write_req_valid;
        o.w_chan_ready = i.write_rsp_req_ready ? 1u : 0u;
        o.w_chan_first = 1u;
        return LAT;
    }
};

} // namespace idma_model
