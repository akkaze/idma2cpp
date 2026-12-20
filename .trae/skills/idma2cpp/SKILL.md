---
name: idma2cpp
description: Rewrite pulp-platform/iDMA RTL into pure C++ latency models with per-module Driver/Monitor/Scoreboard checks. Use when converting iDMA SystemVerilog inside-out leaf-first, adding compute() latency returns, wiring Verilator verilate() testbenches, or writing mkdocs d2 docs.
---

# idma2cpp：iDMA RTL → 纯 C++ 改造方法

把 `idma/` 子模块中的 SystemVerilog **从内往外、从小往大**改写为纯 C++，
每步用对拍保证功能与 latency 正确，并同步写 mkdocs 文档。

## 1. 黄金 RTL 与顺序

1. `idma/` 是 `pulp-platform/iDMA` 的 git submodule，固定 `v0.7.4`（`a6b1d66`），不改动。
2. 叶子先行：无子模块依赖的模块最先改；复用次数最多的最内层叶子优先。
3. 父模块 = 组装已验证子模型：C++ 类持有子模型对象，与 RTL 实例化结构一一对应。
4. 顶层最后：复用全部子模型，严格对拍 checksum 与 `done_cycle`。
5. 命名一一对应、小写蛇形：
   `idma_transfer_id_gen.sv` ↔ `transfer_id_gen_cpp.h`；
   `verif/common` 下的类用 PascalCase。

当前顺序：backend 叶子 → 协议适配 → midend → frontend → generated 顶层。

## 2. compute() 契约

- `int compute(...) const` **返回值就是 latency**；功能输出走引用。
- `const` + 无状态、可重入；**时序状态显式外置**（计数器的 `next_q`、FIFO 队列、累加器）。
- 固定延迟给 `static constexpr int LAT`；数据相关延迟只能走返回值。
- 位宽语义集中在 `bit_util.h`：`mask<W>()`、`sign_extend<W>()`。

## 3. latency 规则

| 结构 | 规则 | 例子 |
|---|---|---|
| 纯组合 | 0 | `legalizer_pow2_splitter` |
| 输出寄存一拍 | 1 | `transfer_id_gen` |
| 逐位串行 | 位宽 | serial_adder 类 |
| 串行复合 | 子模块返回值求和 + 自身寄存 | fir / sink |
| 并行支路 | `max(各支路)` + 汇聚级 | parallel_pipe |
| 数据相关 | 运行时返回 | varlat |

排队/反压不属于单模块 latency；模块 latency 在 `out_ready` 恒 1 下测量。
顶层总拍数用各阶段事件拍号的 `max` 递推复现。

## 4. 每模块 Driver/Monitor/Scoreboard

- 参数化类型（`addr_t`、`len_t`）或非法默认值（`IdWidth=-1`）先写 wrapper 固定。
- 带 `stream_if` 的模块展平为 `in_valid/in_ready/in_data/out_valid/out_ready/out_data`。
- C++ 模型是纯函数：`for` 循环算功能，返回值带 latency；不摆流水、不 `wait()`、不要时钟。
- Driver 在握手/启动成功那拍调 C++ 模型拿 expected，并记 `issue_cycle`。
- Monitor 在响应拍采 RTL 输出，记 `resp_cycle`。
- Scoreboard 输出用 `std::tuple`，判定
  `resp_cycle - issue_cycle - stall == compute()`。
- 统一使用 `verif/common/tb_env.h`：`ClockDriver`、`ManualDriver`、`Monitor`、
  `StreamMonitor`、`Scoreboard`；不手写驱动/采样循环。
- 纯组合：`issue == resp`，`LAT=0`；寄存器输出：下一拍采样，`LAT=1`。

## 5. 构建

- 用 Verilator 官方 CMake 包的 **`verilate()`**，不要手写 `add_custom_command`。
- RTL 直接引用 `idma/src/...`，不复制黄金 RTL。
- lint waiver：
  `-Wno-DECLFILENAME -Wno-UNUSEDSIGNAL -Wno-UNUSEDPARAM -Wno-WIDTHTRUNC
   -Wno-WIDTHEXPAND -Wno-SYNCASYNCNET -Wno-PINCONNECTEMPTY`。
- 每个模块一个 `add_test`，`ctest` 全过才算完成。

## 6. 文档与 d2

- 每模块一页：RTL 功能 → C++ 模型 → latency 推导 → 对拍方法 → 结果链接。
- 另有方法论页与结果汇总页（真实数值，不虚构）。
- d2：每图 `**.style.font-size: 26`，边标签
  `(** -> **)[*].style.font-size: 26`，边默认
  `(** -> **)[*].style.stroke: "#6c8ebf"`。
- 结构图 `direction: down`；模块=矩形、数据源=椭圆、存储=圆柱。
- 统一 **tala** 布局（`mkdocs.yml` 的 `plugins.d2.layout: tala`）。
- `top` 是 d2 保留字段，容器名用 `top_mod`。
- 完成标准：该模块 `ctest` PASS + `mkdocs build` 无 ERROR。
