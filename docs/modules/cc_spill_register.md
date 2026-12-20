# 依赖 ④ · cc_spill_register_flushable / cc_spill_register（两级寄存）

> RTL：`deps/common_cells/src/cc_spill_register_flushable.sv`、`cc_spill_register.sv`
> C++：[common_cells2cpp](https://github.com/akkaze/common_cells2cpp) · `cc_spill_register_flushable_cpp.h` / `cc_spill_register_cpp.h`（submodule）
> wrapper：`cc_spill_register_flushable_wrap.sv` / `cc_spill_register_wrap.sv`（W=32）

## RTL 功能

A/B 两槽寄存器，完全切断输入输出组合路径：`ready_o = !a_full || !b_full`，
`valid_o = a_full | b_full`，`data_o = b_full ? b_data : a_data`。
flushable 版本额外支持 `flush_i`（排空）与 `clr_i`（清空）；
`cc_spill_register` 是固定 clr/flush=0 的向后兼容包装。
iDMA 的 `cc_stream_fifo_optimal_wrap`（Depth=2 分支）与 inst64_top 使用。

## C++ 模型（事务级）

恒等映射 + **LAT = 1**（A 槽寄存一拍）；flush/clr 属握手细节，由顶层事件拍号计入。

## latency 推导

`out_ready` 恒 1 的稳态下数据经 A 槽一拍直通 ⇒ 每笔 **LAT = 1**。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `StreamDriver` | valid/ready 握手推进 216 笔激励 |
| Monitor | `StreamMonitor` | `out_valid && out_ready` 拍采样 |
| Scoreboard | `Scoreboard<uint32_t>` | 输出相等 + `resp-issue==1` |

## 对拍结果

- 两个模块各 216 笔（定向 16 + 随机 200），**PASS**。
