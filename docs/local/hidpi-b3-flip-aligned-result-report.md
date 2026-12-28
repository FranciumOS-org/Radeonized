# 子代理检查报告 — 对齐 stride 后 flip pitch 实测结果

## 1. 任务与阶段

- 阶段：B3 1440×900 对齐 stride 实验后的 flip pitch 探针验证
- 构建 UUID：`D1225267-73E7-3670-99A9-33FD2666D561`
- 条件：`-rbgpufb1440diag` + 四个 B3 token
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-flip-pitch-aligned-report.md`

## 2. 1600×1000（正常）

```text
RBFBAmtrFlipPitchSets = 780
RBFBAmtrFlipPitchBad  = 0
RBFBAmtrFlipPitchExp  = 3200
RBFBAmtrFlipPitch     = 3200
RBFBScaledActiveIdx   = 1
```

## 3. 1440×900（花屏，等待 10 秒）

```text
RBFBAmtrFlipPitchSets = 23
RBFBAmtrFlipPitchBad  = 23
RBFBAmtrFlipPitchExp  = 2944
RBFBAmtrFlipPitch     = 2880
RBFBScaledActive     = Yes
RBFBScaledActiveIdx   = 0
```

用户随后切回 1600×1000，观察桌面/鼠标正常、未发现冻结。

## 4. 判读

1. 探针已正确对齐期望值：1440 下 `PitchExp=2944`，表示驱动向
   WindowServer 报告了 512B 对齐后的 11776B bytesPerRow / 2944px stride。
2. **但 WindowServer 实际提交的 flip 资源 pitch 是 2880**，不是 2944；
   `PitchBad=23` 与 23 次 flip 全部不一致一致。说明：
   - 报告给 CoreDisplay 的 bytesPerRow=11776 仅让 Display Pipe 事务通过；
   - WindowServer 仍按模式宽度 2880 创建/提交了 2880 像素行距的 surface；
   - 当前驱动写入 HUBP pitch=2943，同时实际翻转面是 2880 行距；两者不匹配，
     画面必然错位/花屏。
3. 1600 档 `Pitch=3200`、`Bad=0` 正常，说明探针与 1600 路径没问题。
4. 结论：下一步受控实验应是 **保持报告给 WindowServer 的对齐 bytesPerRow
   （事实验证为能通过事务提交），但把 HUBP pitch 恢复为实际 flip 面的
   2880-1=2879**；或找出如何让 WindowServer 真正按 2944 stride 分配资源。
   当前 HUBP pitch=2943 与实测 2880 不匹配是花屏的直接原因。

## 5. 边界

- 1440 继续默认禁用；用户已删除 diag token 并重启；
- 本次没有改源码，只记录现场事实；
- 前置事实：512B 对齐让 Display Pipe 事务提交成功、amtr 恢复，但真实
  flip pitch 显示 Surface 并未变成 2944。
