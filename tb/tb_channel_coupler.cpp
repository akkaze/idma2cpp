// 对拍：idma_channel_coupler（AW/W 通道耦合，NumAxInFlight=2）
// 验证：
//   1. decoupled AW 入队后第 1 拍到队头即释放（LAT=1）
//   2. coupled AW 需等待 W 首拍 credit 才能释放
//   3. credit 银行：W 首拍先到时 credit 累加，后续 coupled AW 立即释放
#include "Vchannel_coupler_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <deque>
#include <tuple>
#include <vector>
#include "backend/channel_coupler_cpp.h"
#include "tb_env.h"

using AwOut = std::tuple<uint32_t>;  // aw_addr_o

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vchannel_coupler_wrap;
    idma_model::channel_coupler_cpp<2, 32, 1, 1> model;
    tb::Scoreboard<uint32_t> sb("channel_coupler_aw");
    tb::ClockDriver<Vchannel_coupler_wrap> clk(dut);
    clk.reset(5);

    // 模型状态
    idma_model::channel_coupler_cpp<2, 32, 1, 1>::state st;
    std::deque<idma_model::channel_coupler_cpp<2, 32, 1, 1>::aw_entry> aw_fifo;
    // 并行记录每笔 AW 的入队拍号（issue cycle），与 aw_fifo 同步
    std::deque<uint64_t> push_cycle;

    const int N = 200;
    for (int t = 0; t < N; ++t) {
        // 激励模式：
        //   t%4==0: 入队一个 coupled AW（地址 0x1000+t）
        //   t%4==1: 入队一个 decoupled AW（地址 0x2000+t）
        //   t%4==2: W 首拍（coupled）到达
        //   t%4==3: 空闲
        const bool push_coupled   = (t % 4 == 0);
        const bool push_decoupled = (t % 4 == 1);
        const bool w_first        = (t % 4 == 2);

        idma_model::channel_coupler_cpp<2, 32, 1, 1>::inputs in;
        in.w_req_valid    = w_first;
        in.w_req_ready    = true;
        in.w_req_first    = w_first;
        in.w_decouple_aw  = false;
        in.aw_valid       = push_coupled || push_decoupled;
        in.aw_decouple_aw = push_decoupled;
        in.aw_req         = push_decoupled ? (0x2000 + t) : (0x1000 + t);
        in.aw_ready_i     = true;  // 下游恒就绪

        // 驱动 DUT
        dut->w_req_valid_i    = in.w_req_valid ? 1 : 0;
        dut->w_req_ready_i    = 1;
        dut->w_req_first_i    = in.w_req_first ? 1 : 0;
        dut->w_decouple_aw_i  = 0;
        dut->aw_addr_i        = static_cast<uint32_t>(in.aw_req);
        dut->aw_decouple_aw_i = in.aw_decouple_aw ? 1 : 0;
        dut->aw_valid_i       = in.aw_valid ? 1 : 0;
        dut->aw_ready_i       = 1;
        dut->eval();

        // 模型推进一拍
        idma_model::channel_coupler_cpp<2, 32, 1, 1>::outputs out;
        model.compute(in, out, st, aw_fifo);

        // 入队拍号记录：与 aw_fifo 同步
        if (in.aw_valid && out.aw_ready_o) {
            push_cycle.push_back(t);
        }

        // 释放时：issue = 入队拍号，lat = 释放拍 - 入队拍
        if (out.aw_valid_o && in.aw_ready_i) {
            const uint64_t issue = push_cycle.front();
            push_cycle.pop_front();
            sb.push_expected(AwOut{static_cast<uint32_t>(out.aw_req_o)},
                             static_cast<int>(t - issue), issue);
        }

        // 采样 DUT 输出
        if (dut->aw_valid_o && dut->aw_ready_i) {
            sb.check(AwOut{dut->aw_addr_o}, t);
        }
        clk.tick();
    }

    // 收尾：清空 FIFO 中剩余的 AW
    for (int t = N; t < N + 10; ++t) {
        idma_model::channel_coupler_cpp<2, 32, 1, 1>::inputs in;
        in.aw_ready_i = true;

        dut->w_req_valid_i = 0;
        dut->aw_valid_i = 0;
        dut->aw_ready_i = 1;
        dut->eval();

        idma_model::channel_coupler_cpp<2, 32, 1, 1>::outputs out;
        model.compute(in, out, st, aw_fifo);

        if (out.aw_valid_o && in.aw_ready_i) {
            const uint64_t issue = push_cycle.front();
            push_cycle.pop_front();
            sb.push_expected(AwOut{static_cast<uint32_t>(out.aw_req_o)},
                             static_cast<int>(t - issue), issue);
        }
        if (dut->aw_valid_o && dut->aw_ready_i) {
            sb.check(AwOut{dut->aw_addr_o}, t);
        }
        clk.tick();
    }

    const int rc = sb.finish();
    delete dut;
    return rc;
}
