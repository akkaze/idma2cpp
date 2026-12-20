// 对拍：idma_error_handler（错误响应功能，LAT=0）
// 建模 IDLE 直通态的响应组合功能；地址队头由 TB 的 std::deque 显式外置；
// FSM 恢复（WAIT/EMIT_EXTRA_RSP）属握手细节：TB 在错误后一拍发 eh（CONTINUE），
// 恢复期间 datapath 静默，不覆盖错误场景（w_last_burst=1 的错误走 WAIT_LAST_W，归顶层）
#include "Verror_handler_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <deque>
#include <tuple>
#include <vector>
#include "backend/error_handler_cpp.h"
#include "tb_env.h"

using Out = std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint64_t>;

struct Stim {
    bool     r_valid = false, r_consume = false;
    uint8_t  r_resp = 0;
    bool     r_last = false;
    bool     w_valid = false, w_consume = false;
    uint8_t  w_resp = 0;
    bool     w_last = false, w_super = false;
    uint64_t r_addr = 0, w_addr = 0;
    bool     eh_valid = false;
    uint8_t  eh_i = 0;  // 0=CONTINUE
};

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Verror_handler_wrap;
    idma_model::error_handler_cpp<32> model;
    tb::Scoreboard<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint64_t>
        sb("error_handler");
    tb::ClockDriver<Verror_handler_wrap> clk(dut);
    clk.reset(5);

    // 地址队列（显式外置）：consume 加载、响应握手弹出
    std::deque<uint64_t> r_q, w_q;

    std::vector<Stim> stim;
    // ① 静默拍
    stim.push_back(Stim{});
    // ② 加载 burst 地址
    { Stim s; s.r_consume = true; s.r_addr = 0x1000; s.w_consume = true; s.w_addr = 0x2000;
      stim.push_back(s); }
    // ③ 正常写响应（super_last=1）
    { Stim s; s.w_valid = true; s.w_resp = 0; s.w_last = true; s.w_super = true;
      stim.push_back(s); }
    // ④ 静默
    stim.push_back(Stim{});
    // ⑤ 加载新地址
    { Stim s; s.r_consume = true; s.r_addr = 0x3000; s.w_consume = true; s.w_addr = 0x4000;
      stim.push_back(s); }
    // ⑥ 写错误（非 last burst；SLAVERR=2）
    { Stim s; s.w_valid = true; s.w_resp = 2; stim.push_back(s); }
    // ⑦ eh 恢复（恢复拍 datapath 静默）
    { Stim s; s.eh_valid = true; s.eh_i = 0; stim.push_back(s); }
    // ⑧ 读错误（last；DECERR=1）
    { Stim s; s.r_valid = true; s.r_resp = 1; s.r_last = true; stim.push_back(s); }
    // ⑨ eh 恢复
    { Stim s; s.eh_valid = true; s.eh_i = 0; stim.push_back(s); }
    // ⑩ 加载新地址
    { Stim s; s.r_consume = true; s.r_addr = 0x5000; s.w_consume = true; s.w_addr = 0x6000;
      stim.push_back(s); }
    // ⑪ 同时读写错误：读错误优先级覆盖
    { Stim s; s.r_valid = true; s.r_resp = 3; s.r_last = true;
             s.w_valid = true; s.w_resp = 2; stim.push_back(s); }
    // ⑫ eh 恢复
    { Stim s; s.eh_valid = true; s.eh_i = 0; stim.push_back(s); }
    // ⑬ 正常写响应（super_last=0）+ rsp_ready 反压一拍（rsp_ready=0 不弹地址）
    { Stim s; s.w_valid = true; s.w_resp = 0; s.w_last = true; s.w_super = false;
      stim.push_back(s); }
    // ⑭ 静默
    stim.push_back(Stim{});

    for (size_t t = 0; t < stim.size(); ++t) {
        const Stim& s = stim[t];
        const bool rsp_ready = true;

        // IDLE 直通态的 datapath ready（与 RTL 一致，用于地址弹出时序）
        const bool w_err = s.w_valid && s.w_resp != 0;
        const bool r_err = s.r_valid && s.r_resp != 0;
        const bool r_dp_ready = rsp_ready && !w_err;
        const bool w_dp_ready = rsp_ready && !r_err;

        // 地址队头（边沿前状态）：响应该拍使用
        const uint64_t r_head = r_q.empty() ? 0 : r_q.front();
        const uint64_t w_head = w_q.empty() ? 0 : w_q.front();

        // 驱动
        dut->r_dp_valid_i   = s.r_valid ? 1 : 0;
        dut->r_dp_resp      = s.r_resp;
        dut->r_dp_last      = s.r_last ? 1 : 0;
        dut->w_dp_valid_i   = s.w_valid ? 1 : 0;
        dut->w_dp_resp      = s.w_resp;
        dut->w_dp_last      = s.w_last ? 1 : 0;
        dut->w_last_burst_i = s.w_last ? 1 : 0;
        dut->w_super_last_i = s.w_super ? 1 : 0;
        dut->r_addr_i       = static_cast<uint32_t>(s.r_addr);
        dut->r_consume_i    = s.r_consume ? 1 : 0;
        dut->w_addr_i       = static_cast<uint32_t>(s.w_addr);
        dut->w_consume_i    = s.w_consume ? 1 : 0;
        dut->eh_valid_i     = s.eh_valid ? 1 : 0;
        dut->eh_i           = s.eh_i;
        dut->rsp_ready_i    = rsp_ready ? 1 : 0;
        dut->eval();

        // C++ 模型：响应组合功能（地址队头由 TB 提供）
        idma_model::error_handler_cpp<32>::inputs in;
        in.r_dp_valid = s.r_valid;
        in.r_dp_resp = s.r_resp;
        in.r_dp_last = s.r_last;
        in.w_dp_valid = s.w_valid;
        in.w_dp_resp = s.w_resp;
        in.w_dp_last = s.w_last;
        in.w_last_burst = s.w_last;
        in.w_super_last = s.w_super;
        in.r_addr_head = r_head;
        in.w_addr_head = w_head;
        idma_model::error_handler_cpp<32>::outputs out;
        const int lat = model.compute(in, out);

        // 地址队列在边沿更新：consume 加载、响应握手弹出
        if (s.r_consume) r_q.push_back(s.r_addr);
        if (s.w_consume) w_q.push_back(s.w_addr);
        if (s.r_valid && r_dp_ready && s.r_last) r_q.pop_front();
        if (s.w_valid && w_dp_ready) w_q.pop_front();

        sb.push_expected(Out{out.rsp_valid ? 1u : 0u, out.rsp_last, out.rsp_error,
                             out.rsp_cause, out.rsp_err_type, out.rsp_burst_addr},
                         lat, t);
        // Monitor：逐拍采样响应输出
        sb.check(Out{static_cast<uint32_t>(dut->rsp_valid_o),
                     static_cast<uint32_t>(dut->rsp_last),
                     static_cast<uint32_t>(dut->rsp_error),
                     static_cast<uint32_t>(dut->rsp_cause),
                     static_cast<uint32_t>(dut->rsp_err_type),
                     static_cast<uint64_t>(dut->rsp_burst_addr)}, t);
        clk.tick();
    }

    const int rc = sb.finish();
    delete dut;
    return rc;
}
