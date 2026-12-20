# 步骤 ④ · idma_init_read（纯组合）

> RTL：`idma/src/backend/idma_init_read.sv`
> C++：`cpp_model/backend/init_read_cpp.h`

## RTL 功能

把 INIT 读响应接入 datapath buffer：

- 根据 `offset/tailer` 生成读对齐 mask。
- 与 `shift` 组合得到 16 lane 的写 buffer mask。
- `in_ready = &(buffer_in_ready | ~mask_in)`：只要求被 mask 选中的 lane 都 ready。
- 用 `r_dp_valid/r_dp_ready/read_rsp_valid` 生成 buffer 写使能、读响应 valid 和
  `read_req_o.rsp_ready`。
- `read_req_i.req_chan` 直接来自 `read_meta_req_i.init.req_chan`；
  `read_meta_ready_o` 直接来自 `read_rsp_i.req_ready`。

纯组合，无时序状态。

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

req: "r_dp_req\noffset/tailer/shift" {shape: oval; style.fill: "#dae8fc"}
rsp: "read_rsp\n数据 + valid" {shape: oval; style.fill: "#dae8fc"}
buf: "buffer_in_ready" {shape: oval; style.fill: "#dae8fc"}
mask: "mask 生成\n+ 16 lane ready" {style.fill: "#fff2cc"; style.stroke: "#d6b656"}
out: "buffer_in_valid\ndata + beat" {shape: oval; style.fill: "#d5e8d4"; style.stroke: "#82b366"}
hs: "读响应握手\nrsp_ready / r_dp_ready" {shape: oval; style.fill: "#d5e8d4"; style.stroke: "#82b366"}

req -> mask {style.stroke-width: 2}
buf -> mask {style.stroke-width: 2}
rsp -> out {style.stroke-width: 2}
mask -> out {style.stroke-width: 2}
mask -> hs {style.stroke-width: 2}
rsp -> hs {style.stroke-width: 2}
```

## C++ 模型

```cpp
int compute(const inputs& i, outputs& o) const
{
    const uint16_t low_mask = (uint16_t)(0xFFFFu << (i.r_dp_offset & 0xFu));
    const uint16_t tail_mask = (i.r_dp_tailer != 0)
        ? (uint16_t)(0xFFFFu >> ((StrbWidth - i.r_dp_tailer) & 0x1Fu))
        : (uint16_t)0xFFFFu;
    const uint16_t read_aligned_in_mask = low_mask & tail_mask;

    const uint32_t concat =
        ((uint32_t)read_aligned_in_mask << 16) | read_aligned_in_mask;
    const uint16_t mask_in = (uint16_t)(concat >> (i.r_dp_shift & 0xFu));

    const uint16_t ready_or = i.buffer_in_ready | (uint16_t)~mask_in;
    const bool in_ready = (ready_or == 0xFFFFu);
    const bool in_valid = i.read_rsp_valid && in_ready && i.r_dp_ready;

    o.buffer_in_valid = in_valid
        ? (i.r_dp_valid ? mask_in : (uint16_t)0) : (uint16_t)0;
    // ... 其余握手与数据直通
    return LAT;
}
```

- 用 `uint16_t` 精确表示 16 个 byte lane。
- `{mask, mask} >> shift` 用 32-bit 临时值复刻，再截断到 16 位。
- `buffer_in` 的 16 字节数据直接来自 `read_rsp`，TB 打包成 `lo/hi` 两个 64-bit 输出。

## latency 推导

纯组合 ⇒ **LAT = 0**。TB 同拍驱动、同拍采样。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `ManualDriver` | 驱动 `r_dp_* / read_meta_* / read_rsp_* / buffer_in_ready` |
| Monitor | `Monitor` | 同拍采样 13 个输出（含 128-bit buffer 数据拆成 lo/hi） |
| Scoreboard | `Scoreboard<...>` | 输出元组整体相等 + `LAT=0` |

## 对拍结果

- 定向 12 笔 + 随机 300 笔，共 **312 笔**
- `PASS: 312 笔输出全部一致（功能 + latency）`

数值汇总见 [对拍结果](../verification.md)。
