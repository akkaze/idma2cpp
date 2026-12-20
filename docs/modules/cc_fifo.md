# 依赖 ① · cc_fifo（核心存储 FIFO）

> RTL：`deps/common_cells/src/cc_fifo.sv`（v2.0.0-beta.3）
> C++：[common_cells2cpp](https://github.com/akkaze/common_cells2cpp) · `cpp_model/deps/common_cells/cc_fifo_cpp.h`（submodule）
> wrapper：`verif/wrappers/cc_fifo_wrap.sv`（W=16、Depth=8、FallThrough=0）

## RTL 功能

cc_stream_fifo 与 cc_fall_through_register 的存储底座：指针 + 计数的深度 8 FIFO，
原始 `push_i/pop_i` 端口（valid/ready 在上层拼接），支持 `clr_i`（清指针 + 存储）与
`flush_i`（只清指针）。

## C++ 模型（事务级）

```cpp
static constexpr int LAT = FallThrough ? 0 : 1;
int compute(const cc_data<W>& din, cc_data<W>& dout) const {
    dout = din;          // 恒等映射
    return LAT;
}
```

- **恒等映射**：FIFO 不做数据变换，功能 = `dout = din`。
- 队列占用、反压、clr/flush 属握手/排队细节，**显式外置**给顶层事件仿真器
  （`std::deque` 持有），模型只承诺"入队 → 下一拍可见"。

## latency 推导

非 FallThrough：写入下一拍出现在 `data_o` ⇒ **LAT = 1**（事务视角，out_ready 恒 1 的
稳态下逐笔成立）。FallThrough=1 的空队直通 ⇒ LAT = 0（见 cc_fall_through_register）。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | 自定义循环 | push 从 cycle 0 起、pop 从 cycle 1 起（稳态占用 1） |
| Monitor | 自定义循环 | pop 有效拍采样 `out_data`；复位态检查 empty/full |
| Scoreboard | `Scoreboard<uint32_t>` | 输出相等 + `resp-issue==1` |

## 对拍结果

- 稳态流水 300 笔 + 复位态检查，**PASS**（功能 + latency）。
