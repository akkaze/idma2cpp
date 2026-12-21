#pragma once
// idma_inst64_top 顶层事件模型：Xdma 前端 -> request FIFO -> ND burst FIFO
// -> backend beat 服务 -> AXI B 响应。
//
// 模型持有两级 FIFO 状态：
//   req_fifo   : 前端 DMA request，深度 DMAReqFifoDepth（默认 3）
//   burst_fifo : nd_midend 分解后的 1D burst，深度默认 4
// 两级队列直接复用 cc_stream_fifo_cpp 的 push/pop/usage/full 状态。
//
// 核心递推：
//   work_units = startup_cycles + sum(每笔传输的 32-bit beat 数)
//                + 1-beat ND burst 的短 burst 边界拍
//   每个非 stall 拍推进一个 work_unit；stall 拍只允许入队/ND 展开。
//   done_cycle = 最后一笔 beat 完成的下一拍（对应 AXI B 响应拍）。
//
// startup_cycles=4 是 inst64 前端/ND/backend 的固定填充开销；
// first_arrival/arrival_interval/stall_period/stall_high 来自 E2E TB 的激励与反压模式。
// 1-beat ND burst 额外 +1 拍；若它不是列表首笔，再 +1 拍（共 +2）。
// 该模型不替代逐模块 compute()，只用于端到端 done_cycle 与队列状态对拍。
#include <algorithm>
#include <cstdint>
#include <vector>

#include "deps/common_cells/cc_stream_fifo_cpp.h"

namespace idma_model {

class inst64_top_event_cpp {
public:
    struct transfer {
        uint32_t len_bytes = 0;
        uint32_t reps = 1;  // 2D 时为外层重复次数；1D 固定 1
    };

    struct input {
        std::vector<transfer> transfers;
        uint32_t first_arrival = 0;    // 第一笔 DMCPY 到 request FIFO 的拍号
        uint32_t arrival_interval = 4; // 连续 DMCPY 的间隔（DMSRC/DMDST + 响应）
        uint32_t req_fifo_depth = 3;   // frontend DMAReqFifoDepth
        uint32_t burst_fifo_depth = 4; // nd_midend -> backend 的 burst 队列深度
        uint32_t startup_cycles = 4;   // 前端/ND/backend 固定填充
        uint32_t stall_period = 9;     // AXI 反压周期
        uint32_t stall_high = 3;       // 每周期内连续拉低 ready 的拍数
    };

    struct fifo_stats {
        uint32_t depth = 0;
        uint32_t max_occupancy = 0;
        uint64_t full_cycles = 0;
    };

    struct result {
        uint64_t done_cycle = 0;
        uint64_t work_units = 0;
        uint64_t stall_cycles = 0;
        uint64_t beats = 0;
        uint64_t bursts = 0;
        uint64_t overhead_units = 0;
        uint64_t first_beat_cycle = 0;
        uint64_t last_beat_cycle = 0;
        fifo_stats req_fifo;
        fifo_stats burst_fifo;
    };

    result run(const input& in) const
    {
        result r;
        constexpr uint32_t kPhysicalDepth = 8;
        const uint32_t req_depth = std::min<uint32_t>(
            std::max<uint32_t>(in.req_fifo_depth, 1u), kPhysicalDepth);
        const uint32_t burst_depth = std::min<uint32_t>(
            std::max<uint32_t>(in.burst_fifo_depth, 1u), kPhysicalDepth);
        r.req_fifo.depth = req_depth;
        r.burst_fifo.depth = burst_depth;

        for (const auto& t : in.transfers)
            r.beats += beats_of(t);
        // 1-beat ND burst 的短 burst 边界开销：
        //   首笔短 burst +1；列表中后续短 burst 再 +1（流水排空）。
        for (size_t i = 0; i < in.transfers.size(); ++i) {
            const uint64_t bpb =
                (static_cast<uint64_t>(in.transfers[i].len_bytes) + 3u) / 4u;
            if (bpb == 1) r.overhead_units += (i == 0 ? 1u : 2u);
        }

        if (in.transfers.empty()) {
            r.done_cycle = in.first_arrival + in.startup_cycles;
            return r;
        }

        // 两级队列直接复用带队列状态的 cc_stream_fifo_cpp。
        cc_model::cc_stream_fifo_cpp<32, kPhysicalDepth> req_q;
        cc_model::cc_stream_fifo_cpp<32, kPhysicalDepth> burst_q;

        size_t next_arrival = 0;
        int64_t expanding = -1;
        uint64_t bursts_left = 0;
        uint64_t beats_per_burst = 0;
        uint64_t current_beats = 0;
        uint64_t overhead_left = r.overhead_units;
        uint32_t startup_left = in.startup_cycles;
        bool first_beat_seen = false;

        const auto all_done = [&]() {
            return next_arrival == in.transfers.size() &&
                   req_q.empty() && expanding < 0 &&
                   burst_q.empty() && current_beats == 0;
        };

        const auto note_req_occ = [&]() {
            r.req_fifo.max_occupancy =
                std::max<uint32_t>(r.req_fifo.max_occupancy, req_q.usage());
        };
        const auto note_burst_occ = [&]() {
            r.burst_fifo.max_occupancy =
                std::max<uint32_t>(r.burst_fifo.max_occupancy, burst_q.usage());
        };

        const auto req_push = [&](size_t idx) {
            if (req_q.usage() >= req_depth) {
                ++r.req_fifo.full_cycles;
                return false;
            }
            req_q.push(cc_model::cc_data<32>::from_u64(
                static_cast<uint64_t>(idx)));
            note_req_occ();
            return true;
        };
        const auto req_pop = [&](size_t& idx) {
            cc_model::cc_data<32> d;
            if (!req_q.pop(d)) return false;
            idx = static_cast<size_t>(d.u64());
            return true;
        };
        const auto burst_push = [&](uint64_t beats) {
            if (burst_q.usage() >= burst_depth) return false;
            burst_q.push(cc_model::cc_data<32>::from_u64(beats));
            note_burst_occ();
            return true;
        };
        const auto burst_pop = [&](uint64_t& beats) {
            cc_model::cc_data<32> d;
            if (!burst_q.pop(d)) return false;
            beats = d.u64();
            return true;
        };

        for (uint64_t cycle = 0; cycle < (uint64_t{1} << 32); ++cycle) {
            // 1) 请求到拍入队；FIFO 满时保持 pending，下一拍重试
            while (next_arrival < in.transfers.size() &&
                   cycle >= in.first_arrival + next_arrival * in.arrival_interval) {
                if (!req_push(next_arrival)) break;
                ++next_arrival;
            }

            // 2) ND 展开：请求出 req_fifo，变成 1D burst 入 burst_fifo。
            //    展开与 backend 的 beat 服务可以同拍进行，不额外占 work_unit。
            if (expanding < 0 && !req_q.empty() &&
                burst_q.usage() < burst_depth) {
                size_t idx = 0;
                if (req_pop(idx)) {
                    expanding = static_cast<int64_t>(idx);
                    const transfer& t =
                        in.transfers[static_cast<size_t>(expanding)];
                    bursts_left = (t.reps == 0 ? 1u : t.reps);
                    beats_per_burst =
                        (static_cast<uint64_t>(t.len_bytes) + 3u) / 4u;
                }
            }
            while (expanding >= 0 && bursts_left > 0 &&
                   burst_q.usage() < burst_depth) {
                if (!burst_push(beats_per_burst)) break;
                ++r.bursts;
                --bursts_left;
                if (bursts_left == 0) expanding = -1;
            }
            if (expanding >= 0 && bursts_left > 0 &&
                burst_q.usage() >= burst_depth) {
                ++r.burst_fifo.full_cycles;
            }

            // 3) AXI 反压拍：只允许上面的入队/展开，不推进 beat
            if (stalled(cycle, in)) {
                ++r.stall_cycles;
                continue;
            }

            // 3b) 1-beat ND burst 的额外边界拍（末笔 beat 之后统一结算）
            if (overhead_left > 0 && all_done()) {
                --overhead_left;
                ++r.work_units;
                if (overhead_left == 0) {
                    r.done_cycle = cycle + 1;
                    return r;
                }
                continue;
            }

            // 4) 固定填充：有 burst 可服务后才开始
            if (startup_left > 0) {
                if (burst_q.empty()) continue;
                --startup_left;
                ++r.work_units;
                continue;
            }

            // 5) 取下一笔 burst
            if (current_beats == 0) {
                if (burst_q.empty()) {
                    if (all_done() && overhead_left == 0) {
                        r.done_cycle = cycle + 1;
                        return r;
                    }
                    continue;
                }
                if (!burst_pop(current_beats)) continue;
                if (current_beats == 0) continue;
            }

            // 6) 一个 beat 一个工作单元
            --current_beats;
            ++r.work_units;
            if (!first_beat_seen) {
                r.first_beat_cycle = cycle;
                first_beat_seen = true;
            }
            r.last_beat_cycle = cycle;

            if (current_beats == 0 && all_done()) {
                // AXI B 响应在最后一笔 beat 的下一拍；
                // 1-beat 短 burst 的额外边界拍由 overhead_left 在后续拍结算。
                if (overhead_left == 0) {
                    r.done_cycle = cycle + 1;
                    return r;
                }
            }
        }

        r.done_cycle = 0;
        return r;
    }

private:
    static uint64_t beats_of(const transfer& t)
    {
        const uint64_t beats_per_rep =
            (static_cast<uint64_t>(t.len_bytes) + 3u) / 4u;
        return beats_per_rep * (t.reps == 0 ? 1u : t.reps);
    }

    static bool stalled(uint64_t cycle, const input& in)
    {
        if (in.stall_period == 0 || in.stall_high == 0) return false;
        return (cycle % in.stall_period) >= (in.stall_period - in.stall_high);
    }
};

} // namespace idma_model
