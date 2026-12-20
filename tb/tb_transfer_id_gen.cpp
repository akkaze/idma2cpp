// 步骤② 对拍：idma_transfer_id_gen（计数器，LAT=1）
// Driver 每拍驱动 issue/retire；Monitor 下一拍采样 next_o/completed_o；
// Scoreboard 验证功能与 lat=1。IdWidth=4，刺激覆盖计数器回绕。
#include "Vtransfer_id_gen_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <tuple>
#include <utility>
#include <vector>
#include "frontend/transfer_id_gen_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vtransfer_id_gen_wrap;
    idma_model::transfer_id_gen_cpp<4> model;
    tb::ClockDriver<Vtransfer_id_gen_wrap> clk(dut);
    tb::Scoreboard<uint32_t, uint32_t> sb("transfer_id_gen");

    auto drv = tb::MakeDriver([&](bool issue, bool retire) {
        dut->issue = issue;
        dut->retire = retire;
        dut->eval();
    });
    auto mon = tb::MakeMonitor([&] {
        return std::tuple<uint32_t, uint32_t>{
            (uint32_t)dut->next_o, (uint32_t)dut->completed_o
        };
    });

    clk.reset(5);

    // 复位值：next=2, completed=1
    if (dut->next_o != 2 || dut->completed_o != 1) {
        std::printf("[TB] FAIL: 复位值 next=%u completed=%u，期望 2/1\n",
                    (unsigned)dut->next_o, (unsigned)dut->completed_o);
        delete dut;
        return 1;
    }

    std::vector<std::pair<bool, bool>> stimuli;
    // 定向：连续 issue 触发 next 回绕
    for (int i = 0; i < 20; ++i) stimuli.push_back({true, false});
    // 定向：连续 retire 触发 completed 回绕
    for (int i = 0; i < 20; ++i) stimuli.push_back({false, true});
    // 定向：同时 issue/retire
    for (int i = 0; i < 10; ++i) stimuli.push_back({true, true});
    // 随机
    uint32_t rng = 1;
    for (int i = 0; i < 200; ++i) {
        rng = rng * 1664525u + 1013904223u;
        stimuli.push_back({(rng & 3u) == 0, (rng & 5u) == 0});
    }

    uint32_t next_q = 2, completed_q = 1;
    bool pending = false;

    for (size_t t = 0; t < stimuli.size(); ++t) {
        // Monitor：采上一拍 issue/retire 后的寄存器输出
        if (pending) {
            if (auto out = mon.sample_if(true))
                sb.check(*out, t);
            pending = false;
        }

        const bool issue = stimuli[t].first;
        const bool retire = stimuli[t].second;
        drv.drive(issue, retire);

        if (issue || retire) {
            uint32_t exp_next = 0, exp_completed = 0;
            const int lat = model.compute(issue, retire, next_q, completed_q,
                                          exp_next, exp_completed);
            sb.push_expected(std::tuple<uint32_t, uint32_t>{exp_next, exp_completed},
                             lat, t);
            pending = true;
        }

        clk.tick();
    }

    // 最后一笔的响应在循环结束后一拍
    if (pending) {
        if (auto out = mon.sample_if(true))
            sb.check(*out, stimuli.size());
    }

    int rc = sb.finish();
    delete dut;
    return rc;
}
