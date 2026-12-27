# 子代理执行报告 — B3 raw cursor 坐标诊断（3bnd-hz）

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 仅增加诊断字段，不改光标定位行为和硬件写路径；未安装/加载 kext。

## 1. 任务与阶段

- 阶段：B3 光标坐标空间诊断
- 基线：`wujie14-680m` @ `fe7e6b6`
- 分支：`wujie14-680m`
- 对应分析：`docs/local/hidpi-b3-cursor-mismatch-analysis.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/fbkext/RBAMDFramebuffer.hpp` | 新增诊断字段 `curLastX/Y`、`curLastActiveW/H`、`curLastScaled` | 否 |
| `src/fbkext/RBAMDFramebufferCursor.cpp` | `setCursorState()` 记录原始 x/y 与当前 scaled/scan 几何；`curPublish()` 发布 `RBFBCurRaw` | 否（只读诊断） |
| `docs/JOURNAL.md` | 3bnd-hz 条目 | 否 |

## 3. 实现说明

- `RBFBCurRaw` 格式：

```text
raw=<x>,<y> scaled=<0|1> active=<W>x<H> scan=<W>x<H>
```

- `raw` 是 IOGraphics 直接传入 `setCursorState()` 的原始 x/y，未做任何换算；
- `active` 在 scaled 激活时为 scaled slot backing 尺寸（例如 3200×2000），
  否则为 `geoW×geoH`，用于确认坐标空间；
- `scan` 为 `geoW×geoH`（2560×1600）。
- 没有改变 `rb_cursor_place()` 的调用坐标、没有修改光标寄存器写入、
  没有新 boot-arg/默认行为变化。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | `hosttest: all passed` |
| fbkext 构建 | `make fbkext` | 成功 UUID `A0CEC2AE-CC29-3FA1-A5BF-169B58108062` |
| 用户实机 | 尚未安装 | 未验证 |

## 5. 预期诊断方法

1. 安装新 UUID 并重启；
2. 选择 1600×1000 模式；
3. 把鼠标移到多个已知逻辑位置（例如中心 800,500、右边界 1599,999），
   同时读取：

```bash
ioreg -rl -c RBAMDFramebuffer | grep -E 'RBFBCurRaw|RBFBCurPipe0|RBFBScaledActive'
```

4. 与 `NSEvent.mouseLocation`（逻辑坐标）对照：
   - 若 `raw` 在 0..1600/0..1000 范围内，则说明 IOGraphics 传入的是逻辑坐标；
   - 若 `raw` 接近 0..3200/0..2000，则说明传入的是 backing 坐标；
   - 若与 `NSEvent.mouseLocation` 相等/等比，即可确定是否需要坐标换算。

## 6. 风险与遗留

- 诊断不改变光标行为，当前光标问题仍存在；
- 该诊断只在安装构建后观察，不会自动修复 1280×800 限制；
- 下一步依据 raw 数据确定坐标空间后再实施最小光标修复。

## 7. 子代理结论

- 是否达成目标：诊断代码就绪，hosttest/fbkext 通过；待用户安装读数。
- 执行代行签名/日期：总指挥 2026-12-27
