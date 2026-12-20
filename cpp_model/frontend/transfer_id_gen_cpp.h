#pragma once
// 对应 idma/src/frontend/idma_transfer_id_gen.sv
// 两个独立计数器：next 在 issue 时递增，completed 在 retire 时递增。
// 输出是寄存器输出，因此 compute() 返回 1，并把状态推进到下一拍。
#include <cstdint>
#include "common/bit_util.h"

namespace idma_model {

template <int IdWidth = 4>
class transfer_id_gen_cpp {
public:
    static constexpr int LAT = 1;

    // 状态显式外置：next_q / completed_q 由调用方持有
    int compute(bool issue, bool retire,
                uint32_t& next_q, uint32_t& completed_q,
                uint32_t& next_o, uint32_t& completed_o) const
    {
        next_o      = next_d(next_q, issue);
        completed_o = completed_d(completed_q, retire);
        next_q      = next_o;
        completed_q = completed_o;
        return LAT;
    }

    static uint32_t next_d(uint32_t q, bool issue)
    {
        const uint32_t max_id = mask<IdWidth>();
        if (q == max_id)
            return issue ? 2u : 1u;
        return issue ? (q + 1u) : q;
    }

    static uint32_t completed_d(uint32_t q, bool retire)
    {
        const uint32_t max_id = mask<IdWidth>();
        if (q == max_id)
            return retire ? 2u : 1u;
        return retire ? (q + 1u) : q;
    }
};

} // namespace idma_model
