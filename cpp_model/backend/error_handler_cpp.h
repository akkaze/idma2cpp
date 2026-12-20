#pragma once
// 对应 idma/src/backend/idma_error_handler.sv —— AXI 读写错误处理（事务级模型）
// 建模 IDLE 直通态的组合响应功能：正常写响应 / 写错误 / 读错误（优先级递增）
//   读错误 > 写错误 > 正常写响应；burst_addr 取自地址队头（r/w 地址队列由调用方持有）
// FSM 恢复流程（WAIT / WAIT_LAST_W / EMIT_EXTRA_RSP / LEG_FLUSH）属握手/恢复细节：
//   由顶层事件拍号计入——错误响应后额外阻塞约 2 拍（等待 eh + 补发响应）
#include <cstdint>
#include "deps/common_cells/cc_data.h"

namespace idma_model {

template <int AddrWidth = 32>
class error_handler_cpp {
public:
    static constexpr int LAT = 0;  // 响应与 datapath 响应同拍组合生成

    // 错误类型（idma_pkg::err_type_e）
    static constexpr uint8_t BUS_READ  = 0;
    static constexpr uint8_t BUS_WRITE = 1;
    static constexpr uint8_t RESP_OKAY = 0;  // axi_pkg::RESP_OKAY

    struct inputs {
        bool     r_dp_valid    = false;
        uint8_t  r_dp_resp     = 0;   // r_dp_rsp_t.resp
        bool     r_dp_last     = false;
        bool     w_dp_valid    = false;
        uint8_t  w_dp_resp     = 0;
        bool     w_dp_last     = false;
        bool     w_last_burst  = false;
        bool     w_super_last  = false;
        uint64_t r_addr_head   = 0;   // 读 burst 地址队头（外部队列）
        uint64_t w_addr_head   = 0;
    };
    struct outputs {
        bool     rsp_valid      = false;
        uint8_t  rsp_last       = 0;
        uint8_t  rsp_error      = 0;
        uint8_t  rsp_cause      = 0;  // pld.cause
        uint8_t  rsp_err_type   = 0;  // pld.err_type
        uint64_t rsp_burst_addr = 0;  // pld.burst_addr
    };

    int compute(const inputs& in, outputs& o) const
    {
        o = outputs{};
        o.rsp_last = in.w_super_last ? 1 : 0;

        // 正常写响应（最低优先级）：最后一个写 burst 且无错误
        if (in.w_dp_resp == RESP_OKAY && in.w_dp_valid && in.w_last_burst) {
            o.rsp_valid = true;
        }
        // 写错误（中优先级）
        if (in.w_dp_resp != RESP_OKAY && in.w_dp_valid) {
            o.rsp_error = 1;
            o.rsp_cause = in.w_dp_resp;
            o.rsp_err_type = BUS_WRITE;
            o.rsp_burst_addr = in.w_addr_head;
            o.rsp_valid = true;
        }
        // 读错误（最高优先级，覆盖前面的赋值）
        if (in.r_dp_resp != RESP_OKAY && in.r_dp_valid) {
            o.rsp_error = 1;
            o.rsp_cause = in.r_dp_resp;
            o.rsp_err_type = BUS_READ;
            o.rsp_burst_addr = in.r_addr_head;
            o.rsp_valid = true;
        }
        return LAT;
    }
};

} // namespace idma_model
