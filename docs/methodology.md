# 改造方法论

目标：把 iDMA 的 SystemVerilog **从内往外、从小往大**改写为纯 C++，
每一步都用对拍证明功能与 latency 正确，并同步更新文档。

## 1. 黄金 RTL 与子模块

- `idma/` 是 [pulp-platform/iDMA](https://github.com/pulp-platform/iDMA) 的 git submodule。
- 固定版本：`v0.7.4`（`a6b1d66`）。
- **不修改子模块内的任何文件**；所有适配放在 `verif/wrappers/`。
- Bender 生成的 `target/rtl/idma_generated.sv` 也视为黄金 RTL，后续按生成后的端口建模。

## 2. 改造顺序

1. **叶子优先**：无子模块依赖的模块先改。
2. **复用最多的先改**：一个叶子被多处实例化时优先。
3. **父模块 = 组装已验证子模型**：C++ 类持有子模型对象，与 RTL 实例化结构一一对应。
4. **顶层最后**：复用全部子模型，严格对拍功能与端到端 `done_cycle`。
5. 命名一一对应、小写蛇形：
   `idma_transfer_id_gen.sv` ↔ `transfer_id_gen_cpp.h`；
   `verif/common` 下的类用 PascalCase。

iDMA 的当前顺序：

```text
backend 叶子（legalizer / init / dataflow / error）
  → 协议适配（AXI / AXIS / OBI / TileLink）
  → midend（rt / nd / mp / transpose）
  → frontend（desc64 / inst64 / reg）
  → idma_generated 顶层
```

## 3. compute() 契约

每个模型统一：

```cpp
int compute(/* 输入 */, /* 输出引用 */) const;
```

- **返回值就是 latency**，单位是拍。
- `const` + 无状态、可重入。
- **时序状态显式外置**：计数器的 `next_q`、FIFO 的队列、累加器的 `acc`
  都由调用方持有，不作为模型成员。
- 固定延迟给 `static constexpr int LAT`；数据相关延迟（如 varlat）只能走返回值。
- 位宽语义集中在 `bit_util.h`：`mask<W>()` 截断、`sign_extend<W>()` 复刻 `$signed`。

### 例子：纯组合

```cpp
int compute(uint32_t addr, uint32_t length, bool length_larger,
            uint32_t& bytes_to_transfer) const
{
    // for 循环/条件分支算功能
    return LAT;  // 0
}
```

### 例子：寄存器输出

```cpp
int compute(bool issue, bool retire,
            uint32_t& next_q, uint32_t& completed_q,
            uint32_t& next_o, uint32_t& completed_o) const
{
    next_o      = next_d(next_q, issue);       // 下一拍输出
    completed_o = completed_d(completed_q, retire);
    next_q      = next_o;                      // 推进状态
    completed_q = completed_o;
    return LAT;                                // 1
}
```

## 4. latency 推导

| 结构 | 规则 | 例子 |
|---|---|---|
| 纯组合 | 0 | `legalizer_pow2_splitter` |
| 输出寄存一拍 | 1 | `transfer_id_gen` |
| 逐位串行 | 位宽 | serial_adder 类 |
| 串行复合 | 子模块返回值求和 + 自身寄存 | fir / sink |
| 并行支路 | `max(各支路)` + 汇聚级 | parallel_pipe |
| 数据相关 | 运行时返回 | varlat |

排队/反压不属于单模块 latency；模块 latency 在 `out_ready` 恒 1 下测量。
顶层总拍数包含排队，用各阶段事件拍号的 `max` 递推复现。

## 5. 每模块 Driver / Monitor / Scoreboard

- 带 `stream_if` 的模块先写 wrapper，展平为
  `in_valid/in_ready/in_data/out_valid/out_ready/out_data`。
- C++ 模型是纯函数：`for` 循环算功能，返回值带 latency；
  **不摆流水、不 `wait()`、不要时钟**。
- Driver 在握手/启动成功那拍调 C++ 模型拿 expected，并记 `issue_cycle`。
- Monitor 在响应拍采 RTL 输出，记 `resp_cycle`。
- Scoreboard 模板化，输出用 `std::tuple` 表达，判定：

```text
resp_cycle - issue_cycle - stall == compute() 返回值
```

- 统一使用 `verif/common/tb_env.h`：
  - `ClockDriver`：时钟/复位/全局拍号
  - `ManualDriver`：脉冲、纯组合等自定义输入
  - `Monitor` / `StreamMonitor`：自定义采样
  - `Scoreboard`：功能 + latency 判定
- 纯组合模块的 `issue` 与 `resp` 同拍，`LAT=0`。
- 寄存器输出模块在下一拍采样，`LAT=1`。

## 6. 构建

- 使用 Verilator 官方 CMake 包的 `verilate()`，不要手写
  `add_custom_command` 建库。
- RTL 路径直接指向 `idma/src/...`，不复制黄金 RTL。
- 参数化类型（`addr_t`、`len_t`）和非法默认值（`IdWidth=-1`）由 wrapper 固定。
- lint waiver 按 iDMA 上游需要：
  `-Wno-DECLFILENAME -Wno-UNUSEDSIGNAL -Wno-UNUSEDPARAM -Wno-WIDTHTRUNC
   -Wno-WIDTHEXPAND -Wno-SYNCASYNCNET -Wno-PINCONNECTEMPTY`。
- 每个模块一个 `add_test`，`ctest` 全过才算完成。

## 7. 文档与 d2

- 每模块一页：RTL 功能 → C++ 模型 → latency 推导 → 对拍方法 → 结果链接。
- 另有方法论页与对拍结果汇总页，数值必须来自真实运行。
- d2：每图 `**.style.font-size: 26`，边标签同步放大
  `(** -> **)[*].style.font-size: 26`，边默认蓝色描边
  `(** -> **)[*].style.stroke: "#6c8ebf"`。
- 结构图 `direction: down`；模块=矩形、数据源=椭圆、存储=圆柱。
- 统一使用 **tala** 布局（`mkdocs.yml` 的 `plugins.d2.layout: tala`）。
- `top` 是 d2 保留字段，容器名用 `top_mod`。
- 完成标准：该模块 `ctest` PASS + `mkdocs build` 无 ERROR。

## 8. 与 rtl2cpp 的差异

- 上游是真实开源项目，RTL 规模大、依赖多：先用 wrapper 隔离参数化类型，
  再按 Bender 的 level 选择叶子。
- 新增 `ManualDriver`，用于没有 valid/ready 的脉冲/组合模块。
- 子模块固定版本，保证对拍可复现；升级 iDMA 时单独提交 submodule 指针。
