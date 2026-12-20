# 依赖 ⑥ · cc_fall_through_register（直通寄存）

> RTL：`deps/common_cells/src/cc_fall_through_register.sv`
> C++：[common_cells2cpp](https://github.com/akkaze/common_cells2cpp) · `cc_fall_through_register_cpp.h`（submodule）
> wrapper：`cc_fall_through_register_wrap.sv`（W=32）

## RTL 功能

只切 ready 路径的直通寄存：内部 `cc_fifo<Depth=1, FallThrough=1>`。空队时
`data_o = data_i` 同拍直通（LAT=0）；非空时寄存一拍。iDMA 的 channel_coupler 使用。

## C++ 模型（事务级）

恒等映射 + **LAT = 0**（空队直通）；反压时的一拍寄存由外部队列承载。

## latency 推导

`out_ready` 恒 1 的稳态下寄存器恒为空：每拍 push 即同拍 pop ⇒ 每笔 **LAT = 0**。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `StreamDriver` | valid/ready 握手推进 216 笔激励 |
| Monitor | `StreamMonitor` | `out_valid && out_ready` 拍采样（与 issue 同拍） |
| Scoreboard | `Scoreboard<uint32_t>` | 输出相等 + `resp-issue==0` |

## 对拍结果

- 216 笔（定向 16 + 随机 200），**PASS**。
