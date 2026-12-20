# 步骤 ① · idma_legalizer_pow2_splitter（纯组合）

> RTL：`idma/src/backend/idma_legalizer_pow2_splitter.sv`
> C++：`cpp_model/backend/legalizer_pow2_splitter_cpp.h`

## RTL 功能

给定当前地址、剩余长度和“长度是否超出 `len_t`”标志，决定这一拍最多能搬多少字节：

- 地址按 `2^OffsetWidth` 对齐时，走 burst：
  - `length_larger=1`：直接搬满 `2^PageAddrWidth`；
  - 否则搬不超过 `length` 的最大 2 的幂。
- 地址非对齐时，走 subword：搬“字内剩余字节”和“剩余长度”中的较小值，
  再向下取最大的 2 的幂。

模块没有任何时序状态，输出只由输入组合决定。

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

addr: "addr_i" {shape: oval; style.fill: "#dae8fc"}
len: "length_i" {shape: oval; style.fill: "#dae8fc"}
large: "length_larger_i" {shape: oval; style.fill: "#dae8fc"}
calc: "对齐判断 + 取 2 的幂" {style.fill: "#fff2cc"; style.stroke: "#d6b656"}
out: "bytes_to_transfer_o" {shape: oval; style.fill: "#d5e8d4"; style.stroke: "#82b366"}

addr -> calc {style.stroke-width: 2}
len -> calc {style.stroke-width: 2}
large -> calc {style.stroke-width: 2}
calc -> out {style.stroke-width: 2}
```

## C++ 模型

```cpp
template <int OffsetWidth = 2, int PageAddrWidth = 3>
class legalizer_pow2_splitter_cpp {
public:
    static constexpr int LAT = 0;

    int compute(uint32_t addr, uint32_t length, bool length_larger,
                uint32_t& bytes_to_transfer) const
    {
        const uint32_t bytes_in_word_left =
            (1u << OffsetWidth) - (addr & ((1u << OffsetWidth) - 1u));
        const uint32_t left = (!length_larger && bytes_in_word_left > length)
                                ? length : bytes_in_word_left;

        uint32_t subword = 0;
        for (int i = 0; i <= OffsetWidth; ++i)
            if (left >= (1u << i)) subword = (1u << i);

        uint32_t burst = 0;
        for (int i = 0; i <= PageAddrWidth; ++i)
            if (length >= (1u << i)) burst = (1u << i);

        const bool aligned = ((addr & ((1u << OffsetWidth) - 1u)) == 0);
        bytes_to_transfer = aligned
            ? (length_larger ? (1u << PageAddrWidth) : burst)
            : subword;
        return LAT;
    }
};
```

- `compute()` 是 `const` 纯函数，没有状态。
- 返回值 `LAT=0`：输入与输出同拍有效。
- 两个 `for` 循环分别实现 subword 与 burst 的“最大 2 的幂”。

## latency 推导

纯组合逻辑 ⇒ **LAT = 0**。TB 在同一拍驱动输入、采样输出，
Scoreboard 判定 `resp - issue = 0`。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `ManualDriver` | 赋值 `addr/length/length_larger`，`eval()` |
| Monitor | `Monitor` | 同拍采样 `bytes_to_transfer` |
| Scoreboard | `Scoreboard<uint32_t>` | 功能相等 + `LAT=0` |

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

drv: "ManualDriver\n驱动 addr/length/larger" {style.fill: "#fff2cc"; style.stroke: "#d6b656"}
dut: "RTL 组合逻辑" {style.fill: "#d5e8d4"; style.stroke: "#82b366"}
mon: "Monitor\n同拍采样" {style.fill: "#dae8fc"; style.stroke: "#6c8ebf"}
sb: "Scoreboard\n功能 + LAT=0" {style.fill: "#e1d5e7"; style.stroke: "#9673a6"}

drv -> dut {style.stroke-width: 2}
dut -> mon {style.stroke-width: 2}
mon -> sb {style.stroke-width: 2}
```

## 对拍结果

- 定向 12 笔 + 随机 200 笔，共 **212 笔**
- `PASS: 212 笔输出全部一致（功能 + latency）`

数值汇总见 [对拍结果](../verification.md)。
