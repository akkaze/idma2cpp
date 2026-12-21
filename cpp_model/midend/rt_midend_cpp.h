#pragma once
// 对应 idma/src/midend/idma_rt_midend.sv —— 实时 midend（事务级模型）
// 结构一一对应 RTL：
//   cc_counter[NumEvents] → cc_stream_arbiter(events) → cc_stream_arbiter(bypass)
//   → cc_stream_fifo(choice) → cc_stream_demux(response)
// 子模型均来自 common_cells2cpp；寄存/RR/FIFO 状态由调用方持有的 state 显式承载。
#include <array>
#include <cstdint>
#include <deque>
#include "deps/common_cells/cc_counter_cpp.h"
#include "deps/common_cells/cc_stream_arbiter_cpp.h"
#include "deps/common_cells/cc_stream_demux_cpp.h"
#include "deps/common_cells/cc_stream_fifo_cpp.h"

namespace idma_model {

template <int NumEvents = 5, int EventCntWidth = 32, int NumOutstanding = 4,
          int NumDim = 2, int AddrWidth = 32>
class rt_midend_cpp {
public:
    static_assert(NumDim >= 2, "NumDim has to be >= 2");
    // 事件溢出当拍组合产生 ND 请求；计数/仲裁状态在边沿推进。
    static constexpr int LAT = 0;

    struct event_config {
        uint32_t event_counts  = 0;
        uint32_t src_addr      = 0;
        uint32_t dst_addr      = 0;
        uint32_t length        = 0;
        uint32_t src_1d_stride = 0;
        uint32_t dst_1d_stride = 0;
        uint32_t num_1d_reps   = 0;
        bool     event_ena     = false;
    };

    struct dim_req {
        uint32_t reps        = 0;
        uint32_t src_strides = 0;
        uint32_t dst_strides = 0;
    };

    struct nd_request {
        uint32_t src_addr = 0;
        uint32_t dst_addr = 0;
        uint32_t length   = 0;
        std::array<dim_req, NumDim - 1> dims{};
    };

private:
    struct ext_request {
        nd_request req{};
        bool src = false;  // 1=bypass, 0=internal
    };

    using counter_model_t = cc_model::cc_counter_cpp<EventCntWidth, false>;
    using event_arbiter_t = cc_model::cc_stream_arbiter_cpp<nd_request, NumEvents>;
    using bypass_arbiter_t = cc_model::cc_stream_arbiter_cpp<ext_request, 2>;

public:
    struct state {
        std::array<typename counter_model_t::state, NumEvents> counters{};
        typename event_arbiter_t::state event_arbiter{};
        typename bypass_arbiter_t::state bypass_arbiter{};
        std::deque<bool> choice_fifo;  // 1=bypass, 0=internal
    };

    struct inputs {
        std::array<event_config, NumEvents> events;
        nd_request bypass_req;
        bool       bypass_valid = false;
        bool       nd_req_ready = false;
        bool       burst_rsp_valid = false;
        bool       burst_rsp_ready = false;  // bypass 响应侧 ready
    };

    struct outputs {
        nd_request nd_req;
        bool       nd_req_valid = false;
        bool       nd_req_ready = false;  // bypass 请求侧 ready
        bool       bypass_rsp_valid = false;
        bool       burst_rsp_ready = false;
    };

    // 推进一拍；子模型组合输出在本拍可见，状态在调用结束时推进到下一拍。
    int compute(const inputs& in, outputs& out, state& st) const
    {
        out = outputs{};

        // 1. 计数器当前输出形成事件请求；此处只观察，握手确定后再推进计数器。
        typename event_arbiter_t::inputs event_in;
        uint64_t event_valid_mask = 0;
        for (int c = 0; c < NumEvents; ++c) {
            const auto cnt = counter_model_t::observe(st.counters[c]);
            if (cnt.overflow) event_valid_mask |= uint64_t{1} << c;
            const auto& ev = in.events[c];
            auto& req = event_in.data[c];
            req.src_addr = ev.src_addr;
            req.dst_addr = ev.dst_addr;
            req.length   = ev.length;
            req.dims[0].reps        = ev.num_1d_reps;
            req.dims[0].src_strides = ev.src_1d_stride;
            req.dims[0].dst_strides = ev.dst_1d_stride;
            if constexpr (NumDim >= 3) {
                req.dims[1].reps        = ev.num_1d_reps;
                req.dims[1].src_strides = ev.src_1d_stride;
                req.dims[1].dst_strides = ev.dst_1d_stride;
            }
        }
        event_in.valid_mask = event_valid_mask;
        event_in.out_ready = false;
        const auto event_preview = event_arbiter_.observe(event_in, st.event_arbiter);

        // 2. bypass/internal 二级仲裁。choice FIFO 反压只进入 oup_ready。
        const bool choice_fifo_ready = st.choice_fifo.size() < NumOutstanding;
        typename bypass_arbiter_t::inputs bypass_in;
        bypass_in.data[0] = ext_request{event_preview.data, false};
        bypass_in.data[1] = ext_request{in.bypass_req, true};
        bypass_in.valid_mask = (event_preview.valid ? 1ull : 0ull) |
                               (in.bypass_valid ? 2ull : 0ull);
        bypass_in.out_ready = in.nd_req_ready && choice_fifo_ready;
        typename bypass_arbiter_t::outputs bypass_out;
        bypass_arbiter_.compute(bypass_in, bypass_out, st.bypass_arbiter);
        out.nd_req = bypass_out.data.req;
        out.nd_req_valid = bypass_out.valid;
        out.nd_req_ready = ((bypass_out.ready_mask >> 1) & 1) != 0;

        // 3. 用二级仲裁的 ready 完成事件仲裁并推进其 RR/LockIn 状态。
        event_in.out_ready = (bypass_out.ready_mask & 1) != 0;
        typename event_arbiter_t::outputs event_out;
        event_arbiter_.compute(event_in, event_out, st.event_arbiter);

        // 4. 响应当前 choice 队头（FallThrough=0，本拍新入队项尚不可见）。
        const bool choice_head = st.choice_fifo.empty() ? false : st.choice_fifo.front();
        cc_model::cc_stream_demux_cpp<2>::inputs rsp_in;
        rsp_in.inp_valid = in.burst_rsp_valid;
        rsp_in.oup_sel = choice_head ? 1 : 0;
        rsp_in.oup_ready_mask = 1ull | (in.burst_rsp_ready ? 2ull : 0ull);
        cc_model::cc_stream_demux_cpp<2>::outputs rsp_out;
        rsp_demux_.compute(rsp_in, rsp_out);
        out.burst_rsp_ready = rsp_out.inp_ready;
        out.bypass_rsp_valid = ((rsp_out.oup_valid_mask >> 1) & 1) != 0;
        const bool rsp_pop = in.burst_rsp_valid && rsp_out.inp_ready &&
                             !st.choice_fifo.empty();
        if (rsp_pop) st.choice_fifo.pop_front();

        // 5. ND 请求握手时，把来源写入 choice FIFO（队列状态外置，模型给恒等变换与 LAT）。
        const bool out_hs = bypass_out.valid && bypass_in.out_ready;
        if (out_hs) {
            const auto choice_in = cc_model::cc_data<1>::from_u64(bypass_out.data.src);
            cc_model::cc_data<1> choice_out;
            choice_fifo_.compute(choice_in, choice_out);
            st.choice_fifo.push_back(choice_out.u64() != 0);
        }

        // 6. cnt_load = event_ready & event_valid；cnt_ena = event_ena & ~event_valid。
        for (int c = 0; c < NumEvents; ++c) {
            typename counter_model_t::inputs cnt_in;
            cnt_in.en = in.events[c].event_ena &&
                        ((event_valid_mask >> c) & 1) == 0;
            cnt_in.load = ((event_out.ready_mask >> c) & 1) &&
                          ((event_valid_mask >> c) & 1);
            cnt_in.down = true;
            cnt_in.d = cc_model::cc_data<EventCntWidth>::from_u64(in.events[c].event_counts);
            typename counter_model_t::outputs cnt_out;
            counters_[c].compute(cnt_in, cnt_out, st.counters[c]);
        }

        return LAT;
    }

private:
    std::array<counter_model_t, NumEvents> counters_{};
    event_arbiter_t event_arbiter_{};
    bypass_arbiter_t bypass_arbiter_{};
    cc_model::cc_stream_fifo_cpp<1, NumOutstanding> choice_fifo_{};
    cc_model::cc_stream_demux_cpp<2> rsp_demux_{};
};

} // namespace idma_model
