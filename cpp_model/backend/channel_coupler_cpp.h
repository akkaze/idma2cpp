#pragma once
// 对应 idma/src/backend/idma_channel_coupler.sv —— AW/W 通道耦合（事务级模型）
// 功能：把 AW 请求缓存在 FIFO 中，等到对应的 W 首拍到达后才释放（减少存储系统拥塞）
//   - decoupled AW（aw_decouple_aw_i=1 入队的 AW）：不等 W，到队头即释放
//   - coupled AW：需要一个 credit（来自 W 首拍 first）才能释放
// 子模块延迟：cc_stream_fifo_optimal_wrap(LAT=1) 缓存 AW；cc_fall_through_register(LAT=0) 切 valid 路径
// 队列状态（AW FIFO）显式外置；credit 计数器与 aw_stall 由本模型持有
#include <cstdint>
#include <deque>

namespace idma_model {

template <int NumAxInFlight = 2, int AddrWidth = 24, int UserWidth = 1, int AxiIdWidth = 1>
class channel_coupler_cpp {
public:
    // AW 经过 FIFO 缓存一拍后到队头；credit 就绪时同拍释放 ⇒ 释放延迟 = 1
    static constexpr int LAT = 1;

    // AW FIFO 条目：(aw 位模式, decoupled 标记)
    struct aw_entry {
        uint64_t bits;
        bool     decoupled;
    };

    // 持久状态：credit 计数器 + W stall 标记
    struct state {
        int  aw_to_send = 0;  // 可释放的 coupled AW 数（credit）
        bool aw_stall   = false;
    };

    struct inputs {
        bool     w_req_valid    = false;
        bool     w_req_ready    = false;
        bool     w_req_first    = false;
        bool     w_decouple_aw  = false;  // 当前 W burst 是否 decoupled
        uint64_t aw_req         = 0;      // 入队的 AW（位模式）
        bool     aw_decouple_aw = false;  // 入队的 AW 是否 decoupled
        bool     aw_valid       = false;
        bool     aw_ready_i     = false;  // 下游 AW ready
    };

    struct outputs {
        uint64_t aw_req_o   = 0;
        bool     aw_valid_o = false;
        bool     aw_ready_o = false;  // AW FIFO 入队 ready
        bool     busy       = false;
    };

    // 推进一拍：in 为本拍输入，st 为持久状态（读写），aw_fifo 为外置 AW 队列（读写）
    // 返回值：本拍成功释放一笔 AW 时返回 LAT（释放相对入队的延迟注解），否则 0
    int compute(const inputs& in, outputs& out, state& st,
                std::deque<aw_entry>& aw_fifo) const
    {
        out = outputs{};

        // ---- AW FIFO 入队（cc_stream_fifo_optimal_wrap, LAT=1）----
        const bool aw_fifo_full = (int)aw_fifo.size() >= NumAxInFlight;
        out.aw_ready_o = !aw_fifo_full;
        if (in.aw_valid && out.aw_ready_o) {
            aw_fifo.push_back(aw_entry{in.aw_req, in.aw_decouple_aw});
        }

        // ---- 队头信息 ----
        const bool aw_valid = !aw_fifo.empty();
        const bool aw_decoupled_head = aw_valid ? aw_fifo.front().decoupled : false;
        out.aw_req_o = aw_valid ? aw_fifo.front().bits : 0;
        out.busy = aw_valid;

        // ---- 首拍 W 到达 → 生成 credit ----
        const bool first = in.w_req_valid && in.w_req_first && !st.aw_stall && !in.w_decouple_aw;
        const bool aw_stall_d = in.w_req_valid && !in.w_req_ready;

        // ---- credit 计数器与释放判定 ----
        int  aw_to_send_d = st.aw_to_send;
        bool aw_sent = false;

        if (aw_valid && aw_decoupled_head) {
            // decoupled AW：直接释放，不消费 credit
            aw_sent = true;
            if (first) aw_to_send_d = st.aw_to_send + 1;
        } else if (aw_valid && (first || (st.aw_to_send != 0))) {
            // coupled AW：本拍 first 到达或已有 credit 则释放
            aw_sent = true;
            const bool aw_ready_decoupled = in.aw_ready_i;  // fall_through 空时直通
            if (aw_ready_decoupled && !first) {
                aw_to_send_d = st.aw_to_send - 1;  // 消费 banked credit
            } else if (!aw_ready_decoupled && first) {
                aw_to_send_d = st.aw_to_send + 1;  // first 到但未被接受，银行
            }
            // aw_ready_decoupled && first：credit 不变（first 的 credit 即消费）
        } else if (first) {
            // 无 AW 可释放但 first 到达：credit 银行 +1
            aw_to_send_d = st.aw_to_send + 1;
        }

        // ---- fall_through_register（LAT=0）：aw_sent → aw_valid_o ----
        out.aw_valid_o = aw_sent;

        // 下游握手成功则从 FIFO 弹出队头
        if (aw_sent && in.aw_ready_i) {
            aw_fifo.pop_front();
        }

        // ---- 更新持久状态 ----
        st.aw_to_send = aw_to_send_d;
        st.aw_stall   = aw_stall_d;

        return (aw_sent && in.aw_ready_i) ? LAT : 0;
    }
};

} // namespace idma_model
