# VCN Phase 2c 验收报告（vcn-p2c）— 静态/构建通过，实机待采集

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`。基线 `0d4cb2f`，提交 `3919308`。
> 日期：2026-12-31。结论：**实现/构建验收通过**；实机属性发布与 vtcaps 变化待用户采集。

## 1. 验收对象

- 报告：`docs/local/vcn-p2c-report.md`（不提交）
- 提交：`3919308`（`src/common/rb_vahw.h`、`src/plugin/RembrandtGPUPeer.cpp`、
  `src/plugin/RembrandtGPUPeer.hpp`、`tools/hosttest/hosttest.c`、
  `tools/hosttest/vahw_test.c`、`docs/JOURNAL.md`）

## 2. 范围与安全核对

| 检查项 | 结果 |
|---|---|
| opt-in、默认关 | 通过：`-rbgpuvahw` 且需 `-rbgpuvcnfw` 且非 stock；不在 `rb_defaults.h` |
| 无硬件写/mailbox | 通过：只发布 IORegistry 属性 |
| 属性来源 | 通过：`AMDRadeonX6000.kext/Info.plist:346-426` 官方 Navi21 值（`IODVDBundleName=AMDRadeonVADriver2`、`IOGVACodec=AMDVCN2`、HEVC decode/encode=1 与 capabilities） |
| RULES 42 | 通过：复制字典，不写借用对象 |
| 未改 `-rbgpuhevc`/2cc/显示/Info.plist | 通过 |
| 未提交用户文件/产物 | 通过 |

## 3. 验证（总指挥复核）

| 检查 | 结果 |
|---|---|
| hosttest | `hosttest: all passed`；`ok vahw` 13 条 |
| break-it | 子代理：5 项真实 FAIL 后恢复 |
| plugin UUID | `5194557F-0692-3D13-823F-5A37D0421063`（与 `dwarfdump` 一致） |
| 依赖/plist | 子代理：`kmutil libraries` 0、`IOGraphicsFamily` 0 |

## 4. 用户实机采集步骤（待执行）

```sh
sudo tools/efi.sh install
sudo tools/efi.sh bootarg add -rbgpuvcnfw -rbgpuvahw
# 重启，等 10 秒
kmutil showloaded | grep -i com.rembrandtgpu      # 期望 5194557F-…
ioreg -rc AMDRadeonX6000_AMDNavi21GraphicsAccelerator -l | grep -E 'IODVDBundleName|IOGVACodec|IOGVAHEVC'
ioreg -rc RembrandtGPUPeer | grep -aoE '"vahw_[a-z0-9_]+" ?= ?[-0-9]+' | sort -u
./build/out/vtcaps 2>&1 | head -30
/usr/bin/log show --last boot --predicate 'eventMessage CONTAINS[c] "AMDRadeonVADriver"' | tail -20
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
```

判读：

- `vahw_on=1`、`vahw_refusal=0`、`vahw_set=1`、`readback_bundle/codec/dec/enc` 为 1 → 属性已发布
  （注意 `was_*` 说明发布前是否存在）；
- `vtcaps`：HEVC 应 YES（此前只靠 `-rbgpuhevc` 也可）；H.264 是否变 YES 是本步关键观察；
- 日志看 `AMDRadeonVADriver2` 是否被加载；ioreg 看属性；
- 若 H.264 仍 no：按报告/后续静态追踪 GVA 的 H.264 入口（不先写 VCN 寄存器）。
- 回滚：`sudo tools/efi.sh bootarg remove -rbgpuvahw`（以及 `-rbgpuvcnfw`）后重启。

## 5. 结论

- **实现/构建验收通过**；实机判读待用户 §4 读数后补签。注意属性广告 ≠ 可解码。

签名：Particle-1（总指挥） 日期：2026-12-31（静态/构建部分）
