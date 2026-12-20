#pragma once
// 对应 idma/src/backend/idma_init_read.sv
// 纯组合：把读响应数据、mask、buffer ready 组合成 buffer 写使能与读响应握手。
// LAT = 0。
#include <cstdint>

namespace idma_model {

class init_read_cpp {
public:
    static constexpr int LAT = 0;
    static constexpr int StrbWidth = 16;

    struct inputs {
        uint32_t r_dp_offset;
        uint32_t r_dp_tailer;
        uint32_t r_dp_shift;
        bool     r_dp_valid;
        bool     r_dp_ready;
        uint64_t meta_req_chan;
        bool     meta_valid;
        uint64_t read_rsp_data_lo;
        uint64_t read_rsp_data_hi;
        bool     read_rsp_valid;
        bool     read_rsp_req_ready;
        uint16_t buffer_in_ready;
    };

    struct outputs {
        uint32_t r_dp_ready;
        uint32_t r_dp_valid;
        uint32_t r_dp_rsp_resp;
        uint32_t r_dp_rsp_last;
        uint32_t r_dp_rsp_first;
        uint32_t read_meta_ready;
        uint64_t read_req_chan;
        uint32_t read_req_valid;
        uint32_t read_req_rsp_ready;
        uint16_t buffer_in_valid;
        uint32_t buffer_in_beat;
        uint64_t buffer_in_lo;
        uint64_t buffer_in_hi;
    };

    int compute(const inputs& i, outputs& o) const
    {
        // read_aligned_in_mask = ('1 << offset) &
        //   ((tailer != 0) ? ('1 >> (StrbWidth - tailer)) : '1)
        const uint16_t low_mask = (uint16_t)(0xFFFFu << (i.r_dp_offset & 0xFu));
        const uint16_t tail_mask = (i.r_dp_tailer != 0)
            ? (uint16_t)(0xFFFFu >> ((StrbWidth - i.r_dp_tailer) & 0x1Fu))
            : (uint16_t)0xFFFFu;
        const uint16_t read_aligned_in_mask = low_mask & tail_mask;

        // mask_in = {m, m} >> shift，取低 16 位
        const uint32_t concat =
            ((uint32_t)read_aligned_in_mask << 16) | read_aligned_in_mask;
        const uint16_t mask_in =
            (uint16_t)(concat >> (i.r_dp_shift & 0xFu));

        // in_ready = &(buffer_in_ready | ~mask_in)
        const uint16_t ready_or = (uint16_t)(i.buffer_in_ready | (uint16_t)~mask_in);
        const bool in_ready = (ready_or == 0xFFFFu);

        const bool in_valid = i.read_rsp_valid && in_ready && i.r_dp_ready;

        o.r_dp_ready      = (i.r_dp_valid && i.r_dp_ready &&
                             i.read_rsp_valid && in_ready) ? 1u : 0u;
        o.r_dp_valid      = (i.read_rsp_valid && in_ready) ? 1u : 0u;
        o.r_dp_rsp_resp   = 0u;
        o.r_dp_rsp_last   = 1u;
        o.r_dp_rsp_first  = 1u;

        o.read_meta_ready   = i.read_rsp_req_ready ? 1u : 0u;
        o.read_req_chan     = i.meta_req_chan;
        o.read_req_valid    = i.meta_valid ? 1u : 0u;
        o.read_req_rsp_ready = (in_ready && i.r_dp_ready) ? 1u : 0u;

        o.buffer_in_valid = in_valid
            ? (i.r_dp_valid ? mask_in : (uint16_t)0)
            : (uint16_t)0;
        o.buffer_in_beat = (i.read_rsp_valid && i.r_dp_ready && i.r_dp_valid)
            ? 1u : 0u;

        o.buffer_in_lo = i.read_rsp_data_lo;
        o.buffer_in_hi = i.read_rsp_data_hi;
        return LAT;
    }
};

} // namespace idma_model
