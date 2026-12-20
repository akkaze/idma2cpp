// 对拍：idma_dataflow_element（字节粒度拷贝缓冲，LAT=1）
// 4 lane 全 valid、out_ready 全 1：word 于 t 拍发出、t+1 拍采出 ⇒ 逐笔 resp-issue==1
#include "Vdataflow_element_wrap.h"
#include "verilated.h"

#include <cstdint>
#include <tuple>
#include <vector>
#include "backend/dataflow_element_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    auto* dut = new Vdataflow_element_wrap;
    idma_model::dataflow_element_cpp<4, 3, true> model;
    tb::Scoreboard<uint32_t> sb("dataflow_element");
    tb::ClockDriver<Vdataflow_element_wrap> clk(dut);
    clk.reset(5);

    for (int t = 0; t < 300; ++t) {
        uint32_t rng = static_cast<uint32_t>(t) * 1664525u + 1013904223u;
        rng ^= rng >> 13;
        const uint32_t word = rng;

        dut->in_valid  = 0xF;
        dut->in_data   = word;
        dut->out_ready = 0xF;
        dut->eval();

        idma_model::dataflow_element_cpp<4, 3, true>::inputs in;
        in.data_i = word;
        idma_model::dataflow_element_cpp<4, 3, true>::outputs out;
        const int lat = model.compute(in, out);
        sb.push_expected(std::tuple<uint32_t>{static_cast<uint32_t>(out.data_o)}, lat, t);

        // Monitor：全部 lane 有效且被接收时采样
        if (dut->out_valid == 0xF && dut->out_ready == 0xF)
            sb.check(std::tuple<uint32_t>{static_cast<uint32_t>(dut->out_data)}, t);
        clk.tick();
    }

    // 收尾：最后一笔在循环结束后一拍可见
    dut->in_valid  = 0;
    dut->out_ready = 0xF;
    dut->eval();
    sb.check(std::tuple<uint32_t>{static_cast<uint32_t>(dut->out_data)}, 300);

    const int rc = sb.finish();
    delete dut;
    return rc;
}
