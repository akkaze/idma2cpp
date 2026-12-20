# 步骤 ② · idma_transfer_id_gen（计数器）

> RTL：`idma/src/frontend/idma_transfer_id_gen.sv`
> C++：`cpp_model/frontend/transfer_id_gen_cpp.h`

## RTL 功能

维护两个独立的事务 ID 计数器：

- `next_q`：每来一个 `issue_i` 加 1，复位为 2。
- `completed_q`：每来一个 `retire_i` 加 1，复位为 1。
- 计数器到 `IdWidth` 全 1 后回绕：
  - 若本拍有事件，回到 2；
  - 若本拍无事件，回到 1。
- `next_o` / `completed_o` 是寄存器输出，因此事件发生后的**下一拍**才能看到新值。

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

issue: "issue_i" {shape: oval; style.fill: "#dae8fc"}
retire: "retire_i" {shape: oval; style.fill: "#dae8fc"}
next: "next_q\nissue 时 +1" {style.fill: "#fff2cc"; style.stroke: "#d6b656"}
comp: "completed_q\nretire 时 +1" {style.fill: "#fff2cc"; style.stroke: "#d6b656"}
next_o: "next_o" {shape: oval; style.fill: "#d5e8d4"; style.stroke: "#82b366"}
comp_o: "completed_o" {shape: oval; style.fill: "#d5e8d4"; style.stroke: "#82b366"}

issue -> next {style.stroke-width: 2}
retire -> comp {style.stroke-width: 2}
next -> next_o {style.stroke-width: 2}
comp -> comp_o {style.stroke-width: 2}
```

## C++ 模型

```cpp
template <int IdWidth = 4>
class transfer_id_gen_cpp {
public:
    static constexpr int LAT = 1;

    int compute(bool issue, bool retire,
                uint32_t& next_q, uint32_t& completed_q,
                uint32_t& next_o, uint32_t& completed_o) const
    {
        next_o      = next_d(next_q, issue);
        completed_o = completed_d(completed_q, retire);
        next_q      = next_o;
        completed_q = completed_o;
        return LAT;
    }

    static uint32_t next_d(uint32_t q, bool issue)
    {
        const uint32_t max_id = mask<IdWidth>();
        if (q == max_id) return issue ? 2u : 1u;
        return issue ? (q + 1u) : q;
    }

    // completed_d 与 next_d 同构
};
```

- 计数器状态 `next_q/completed_q` 显式外置，`compute()` 保持 `const`。
- `compute()` 返回的是**下一拍寄存器输出**，因此 `LAT=1`。
- `mask<IdWidth>()` 复刻 RTL 的全 1 回绕边界。

## latency 推导

事件在拍 `t` 生效，`next_o/completed_o` 在拍 `t+1` 更新 ⇒ **LAT = 1**。
TB 在事件拍调模型，下一拍采样 RTL 输出，Scoreboard 判定 `resp - issue = 1`。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `ManualDriver` | 每拍驱动 `issue/retire` |
| Monitor | `Monitor` | 下一拍采样 `next_o/completed_o` |
| Scoreboard | `Scoreboard<uint32_t,uint32_t>` | 双输出功能 + `LAT=1` |

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

clk: "ClockDriver\n复位 + 拍号" {style.fill: "#dae8fc"; style.stroke: "#6c8ebf"}
drv: "ManualDriver\nissue/retire" {style.fill: "#fff2cc"; style.stroke: "#d6b656"}
dut: "transfer_id_gen\nRTL" {style.fill: "#d5e8d4"; style.stroke: "#82b366"}
mon: "Monitor\n下一拍采样" {style.fill: "#dae8fc"; style.stroke: "#6c8ebf"}
sb: "Scoreboard\n(next, completed)" {style.fill: "#e1d5e7"; style.stroke: "#9673a6"}

clk -> dut {style.stroke-dash: 3}
drv -> dut {style.stroke-width: 2}
dut -> mon {style.stroke-width: 2}
mon -> sb {style.stroke-width: 2}
```

## 对拍覆盖

- 复位值检查：`next=2`、`completed=1`。
- 连续 20 次 `issue`：覆盖 `next` 回绕。
- 连续 20 次 `retire`：覆盖 `completed` 回绕。
- 10 次 `issue` 与 `retire` 同拍。
- 200 拍随机激励。

共 **125 笔事件**：

```text
[transfer_id_gen] PASS: 125 笔输出全部一致（功能 + latency）
```

数值汇总见 [对拍结果](../verification.md)。
