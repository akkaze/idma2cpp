#pragma once
// 对应 idma/src/backend/idma_legalizer_page_splitter.sv
// 纯组合：根据地址、burst 模式与长度约束，计算到页边界的剩余字节数。
// LAT = 0。
#include <cstdint>

namespace idma_model {

template <int BurstLen = 8, int OffsetWidth = 2, int PageAddrWidth = 5>
class legalizer_page_splitter_cpp {
public:
    static constexpr int LAT = 0;

    int compute(uint32_t addr, bool not_bursting, bool reduce_len,
                uint32_t max_llen, uint32_t& num_bytes_to_pb) const
    {
        // 页地址宽度：非 burst 只看字内偏移；burst 时由 BurstLen 或用户约束决定
        uint32_t page_addr_width;
        if (not_bursting) {
            page_addr_width = OffsetWidth;
        } else {
            page_addr_width = OffsetWidth + (reduce_len ? max_llen : BurstLen);
            // 页最大 4KiB
            if (page_addr_width > 12u) page_addr_width = 12u;
        }

        const uint32_t page_size = 1u << page_addr_width;

        // 只保留页内偏移的低 page_addr_width 位
        uint32_t page_offset = 0;
        for (int i = 0; i < PageAddrWidth; ++i) {
            if (page_addr_width > static_cast<uint32_t>(i))
                page_offset |= ((addr >> i) & 1u) << i;
        }

        num_bytes_to_pb = page_size - page_offset;
        return LAT;
    }
};

} // namespace idma_model
