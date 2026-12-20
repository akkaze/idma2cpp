#pragma once
// 对应 idma/src/backend/idma_legalizer_pow2_splitter.sv
// 纯组合：地址对齐时输出不超过页边界的最大 2 的幂，否则输出字内可用的最大 2 的幂。
// LAT = 0。
#include <cstdint>

namespace idma_model {

template <int OffsetWidth = 2, int PageAddrWidth = 3>
class legalizer_pow2_splitter_cpp {
public:
    static constexpr int LAT = 0;

    int compute(uint32_t addr, uint32_t length, bool length_larger,
                uint32_t& bytes_to_transfer) const
    {
        // 当前字内还剩多少字节（1..2^OffsetWidth）
        const uint32_t bytes_in_word_left =
            (1u << OffsetWidth) - (addr & ((1u << OffsetWidth) - 1u));

        // 字内剩余字节与传输长度取小；length 超出 len_t 时只看字内
        const uint32_t bytes_in_world_left_to_transfer =
            (!length_larger && bytes_in_word_left > length)
                ? length
                : bytes_in_word_left;

        // 字内最大 2 的幂（用于非对齐 subword）
        uint32_t subword_bytes_to_transfer = 0;
        for (int i = 0; i <= OffsetWidth; ++i) {
            if (bytes_in_world_left_to_transfer >= (1u << i))
                subword_bytes_to_transfer = (1u << i);
        }

        // 长度方向最大 2 的幂（用于 burst）
        uint32_t burst_bytes_to_transfer = 0;
        for (int i = 0; i <= PageAddrWidth; ++i) {
            if (length >= (1u << i))
                burst_bytes_to_transfer = (1u << i);
        }

        const bool aligned_address =
            ((addr & ((1u << OffsetWidth) - 1u)) == 0);

        if (aligned_address) {
            bytes_to_transfer = length_larger
                ? (1u << PageAddrWidth)
                : burst_bytes_to_transfer;
        } else {
            bytes_to_transfer = subword_bytes_to_transfer;
        }
        return LAT;
    }
};

} // namespace idma_model
