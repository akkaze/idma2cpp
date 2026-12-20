#pragma once
// 对应 idma/src/backend/idma_dataflow_element.sv —— 字节粒度拷贝缓冲（事务级模型）
// iDMA 例化配置：BufferDepth=3、SameCycleRW=1、RegFlags=0、AheadSlot=0（gen_stock 分支）
// 功能 = 每 lane 恒等映射；入队数据下一拍可见 ⇒ LAT=1
// 队列状态（每 lane 一个深度 3 的 passthrough FIFO）显式外置，由调用方持有
#include <cstdint>
#include "deps/common_cells/cc_data.h"
#include "deps/common_cells/cc_passthrough_stream_fifo_cpp.h"

namespace idma_model {

template <int StrbWidth = 4, int BufferDepth = 3, bool SameCycleRW = true>
class dataflow_element_cpp {
public:
    static constexpr int LAT = 1;

    struct inputs {
        uint64_t data_i = 0;  // StrbWidth 字节打包
    };
    struct outputs {
        uint64_t data_o = 0;
    };

    int compute(const inputs& in, outputs& out) const
    {
        // 每 lane 独立恒等映射：byte_o[i] = byte_i[i]
        for (int i = 0; i < StrbWidth; ++i) {
            const uint64_t byte_v = (in.data_i >> (8 * i)) & 0xffull;
            out.data_o |= byte_v << (8 * i);
        }
        return LAT;
    }
};

} // namespace idma_model
