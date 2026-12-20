# 步骤 ⑧ · idma_nd_midend（ND → 1D 分解）

> RTL：`idma/src/midend/idma_nd_midend.sv`（NumDim=3、addr 32-bit、RepWidths 全 32）
> C++：`cpp_model/midend/nd_midend_cpp.h`
> wrapper：`verif/wrappers/nd_midend_wrap.sv`

## RTL 功能

把 N 维传输拆成 1D burst 流交给 backend：`d_req[0]` 为最内层维度，每维一个
`idma_nd_counter` 计数器（复位值 1，clear 回 1，en 递增，done = counter==reps）；
`stride_sel` = 上一拍 stage_clear 的 popcount，决定本拍地址累加寄存器步进哪一维的
stride，`stride_sel==NumDim-1` 时地址复位回基址（整批完成）。
reps==0 的维被 stage_zero 旁路；全部 reps==0 时不进 backend，直接回
`ND_MIDEND` 错误响应。地址推进是**累加器语义**（每拍只加一维 stride），并非
简单的嵌套循环偏移——模型按 RTL 逐拍语义复刻（已对 3×2 序列手工核对）。

## C++ 模型（事务级）

```cpp
int compute(const nd_request& nd, std::vector<burst>& out) const;
// out = 1D burst 列表（顺序 = RTL 发射顺序，含 opt.last 与流式位置 idx）
// 返回值 = 整批延迟注解：ready 恒 1 时第 k 个 burst 在请求后第 k 拍可见
//          ⇒ 返回 N-1（最后一笔的流式位置）；全零传输返回 0
zero_response(nd);  // 全零传输的错误响应（valid=1, error=1, err_type=ND_MIDEND）
```

- 发射循环复刻 RTL 状态机：计数器链（clear/en 按 stage_done 求与）、
  stage_done 组合于计数器寄存值、stride_sel popcount、地址累加寄存器。
- 全零检测与错误响应为组合语义（LAT=0）。

## latency 推导

每笔 burst 组合于状态与请求 ⇒ 第 k 笔在请求后第 k 拍发射（ready 恒 1）；
整批注解 = N-1。全零传输的响应同拍（LAT=0）。

## Driver / Monitor / Scoreboard

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | 自定义循环 | 5 个 ND 场景（3×2 / 1×1 / 高维零 / 全零 / 2×3），valid 保持至 ready |
| Monitor | 自定义循环 | burst 握手拍采样 5 字段元组；全零拍采样错误响应 |
| Scoreboard | `Scoreboard` ×2 | burst 元组 + 逐笔延迟 = idx；响应元组 + LAT=0 |

## 对拍结果

- 18 笔 burst + 1 笔错误响应，**PASS**。
