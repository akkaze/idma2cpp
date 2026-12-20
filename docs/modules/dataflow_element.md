# 步骤 ⑥ · idma_dataflow_element（字节粒度拷贝缓冲）

> RTL：`idma/src/backend/idma_dataflow_element.sv`
> C++：`cpp_model/backend/dataflow_element_cpp.h`
> wrapper：`verif/wrappers/dataflow_element_wrap.sv`（BufferDepth=3、SameCycleRW=1、StrbWidth=4）

## RTL 功能

datapath 中间的字节粒度缓冲：`StrbWidth` 个 lane，每 lane 一个
`cc_passthrough_stream_fifo`（Depth=3、SameCycleRW=1，gen_stock 分支；
`RegFlags/AheadSlot` 变体未覆盖）。lane 独立握手，dataflow 的"蓄水池"。

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

in: "data_i / valid_i\n(4 lane)" {shape: oval; style.fill: "#dae8fc"}
lanes: "lane 0..3\ncc_passthrough_stream_fifo\nDepth=3" {style.fill: "#fff2cc"; style.stroke: "#d6b656"}
out: "data_o / valid_o\n(4 lane)" {shape: oval; style.fill: "#d5e8d4"; style.stroke: "#82b366"}

in -> lanes {style.stroke-width: 2}
lanes -> out {style.stroke-width: 2}
```

## C++ 模型（事务级）

```cpp
static constexpr int LAT = 1;
int compute(const inputs& in, outputs& out) const {
    for (int i = 0; i < StrbWidth; ++i)          // 每 lane 恒等映射
        out.data_o |= byte(in.data_i, i) << (8 * i);
    return LAT;
}
```

每 lane 的队列状态（深度 3 passthrough FIFO）显式外置，由调用方持有；
模型承诺"lane 入队 → 下一拍可见"。

## latency 推导

`out_ready` 全 1 的稳态下每 lane 占用恒为 1 ⇒ 每 word **LAT = 1**。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | 自定义循环 | 4 lane 全 valid、out_ready 全 1，逐拍推 word |
| Monitor | 自定义循环 | `out_valid==0xF && out_ready==0xF` 拍采样打包 word |
| Scoreboard | `Scoreboard<uint32_t>` | 输出相等 + `resp-issue==1` |

## 对拍结果

- 300 笔 + 收尾拍，**PASS**（功能 + latency）。
