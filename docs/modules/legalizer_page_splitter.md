# 步骤 ③ · idma_legalizer_page_splitter（纯组合）

> RTL：`idma/src/backend/idma_legalizer_page_splitter.sv`
> C++：`cpp_model/backend/legalizer_page_splitter_cpp.h`

## RTL 功能

计算当前地址到页边界的剩余字节数，供 backend 决定这一拍最多搬多少字节：

- 非 burst：页宽度只看字内偏移 `OffsetWidth`。
- burst：页宽度 = `OffsetWidth + (reduce_len ? max_llen : BurstLen)`，
  并限制最大 4 KiB（12 位）。
- `page_size = 1 << page_addr_width`。
- `page_offset` 只保留地址的低 `page_addr_width` 位。
- 输出 `num_bytes_to_pb = page_size - page_offset`。

纯组合，无时序状态。

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

addr: "addr_i" {shape: oval; style.fill: "#dae8fc"}
mode: "not_bursting / reduce_len / max_llen" {shape: oval; style.fill: "#dae8fc"}
paw: "计算 page_addr_width\n并限制 ≤ 12" {style.fill: "#fff2cc"; style.stroke: "#d6b656"}
calc: "page_size − page_offset" {style.fill: "#fff2cc"; style.stroke: "#d6b656"}
out: "num_bytes_to_pb_o" {shape: oval; style.fill: "#d5e8d4"; style.stroke: "#82b366"}

addr -> calc {style.stroke-width: 2}
mode -> paw {style.stroke-width: 2}
paw -> calc {style.stroke-width: 2}
calc -> out {style.stroke-width: 2}
```

## C++ 模型

```cpp
template <int BurstLen = 8, int OffsetWidth = 2, int PageAddrWidth = 5>
class legalizer_page_splitter_cpp {
public:
    static constexpr int LAT = 0;

    int compute(uint32_t addr, bool not_bursting, bool reduce_len,
                uint32_t max_llen, uint32_t& num_bytes_to_pb) const
    {
        uint32_t page_addr_width;
        if (not_bursting) {
            page_addr_width = OffsetWidth;
        } else {
            page_addr_width = OffsetWidth + (reduce_len ? max_llen : BurstLen);
            if (page_addr_width > 12u) page_addr_width = 12u;
        }

        const uint32_t page_size = 1u << page_addr_width;

        uint32_t page_offset = 0;
        for (int i = 0; i < PageAddrWidth; ++i)
            if (page_addr_width > static_cast<uint32_t>(i))
                page_offset |= ((addr >> i) & 1u) << i;

        num_bytes_to_pb = page_size - page_offset;
        return LAT;
    }
};
```

- 纯函数、无状态，`LAT=0`。
- `for` 循环复刻 RTL 的动态位选：只保留页内偏移的低 `page_addr_width` 位。
- `12` 位上限对应 4 KiB 页。

## latency 推导

纯组合 ⇒ **LAT = 0**。TB 同拍驱动、同拍采样，Scoreboard 判定 `resp - issue = 0`。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `ManualDriver` | 赋值 `addr/not_bursting/reduce_len/max_llen` |
| Monitor | `Monitor` | 同拍采样 `num_bytes_to_pb` |
| Scoreboard | `Scoreboard<uint32_t>` | 功能相等 + `LAT=0` |

## 对拍结果

- 定向 12 笔 + 随机 200 笔，共 **212 笔**
- `PASS: 212 笔输出全部一致（功能 + latency）`

数值汇总见 [对拍结果](../verification.md)。
