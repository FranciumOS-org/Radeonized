# 3bnd-hn WUJIE 14 680M 验收报告

## 1. 概要 / 结论

测试机：MECHREVO WUJIE 14，Ryzen 7 7735H，Radeon 680M（1002:1681 rev 0x06），
2560x1600 120Hz eDP，macOS Tahoe 26.7.3，16 GB，2 GB VRAM。

v2.0.1 在该机上的故障表现为：屏幕停在最后一次开机画面，鼠标可移动，截图正常。
根因是默认开启的 `-rbgpufbcursor` 使永久 NDRV 预留扩大到 17 MiB，与 framebuffer
默认发布的 16 MiB `ATY,fb_offset` 窗口重叠 1 MiB，显示管线分配被拒绝后从未配置。

修复分支 `wujie14-680m`（commit `c223d6f`）已在用户安装并重启后实测通过：
不依赖任何 boot-arg 规避项即可进入桌面，主平面恢复正常，问题已解决。

## 2. 问题是什么（root cause chain）

v2.0.1 症状（原始证据）：

- 屏幕停留在最后一次开机画面，光标可移动，截图正常。
- 驱动日志：`2kt: set_display_mode_and_vram returned FALSE — VRAM reservation over the adopted pipes still fails`。
- `AmtrSets=0`，`HubpWrites=0`，`RBFBHubpOrig=0xF400000000`。

根因链：

1. 默认开启的 `-rbgpufbcursor` 按 2560x1600 启动画面（`0xFA0000`）计算光标位置，
   光标落在 VRAM 偏移 `0x1000000`。
2. 插件将永久 NDRV 预留扩大到 `0x1100000`（17 MiB）。
3. framebuffer 默认发布的 `ATY,fb_offset` 为 `0x1000000`、`ATY,fb_size` 为 `0xFA0000`，
   因此 X6000 的显示管线预留 `[16 MiB, 31.6 MiB)` 与 `[0, 17 MiB)` 重叠 1 MiB。
4. `2bp` 只匹配相同 offset 的冲突，因此没有释放并重试。
5. 管线从未配置，CoreDisplay 将显示标记为 offline，主平面从未接管；
   光标平面独立工作，因此出现“画面冻结但光标可动、截图正常”。

## 3. 怎么解决（code changes + no boot-arg workaround needed）

修复位于分支 `wujie14-680m`，commit `c223d6f`，不修改 boot-args：

- `src/common/rb_cursor.h`：新增 `rb_aty_offset_above(want, resv_end)`，
  当请求的 ATY 起始偏移落入永久预留时将其抬到预留末尾之上。
- `src/fbkext/RBAMDFramebuffer.cpp`：在 `start` 中，当 ATY 已 armed 时计算
  `resv_end = max(dmubmove 10 MiB 若开启, cursor_off + 1 MiB)`，将
  `ATY,fb_offset` 移到该预留之上；发布 `RBFBAtyResvEnd` 与 `RBFBAtyShifted`。
  1080p 仍保持 16 MiB；2560x1600 自动移到 17 MiB，无需任何 boot-arg。
- `src/plugin/kern_start.cpp`：修复 `rbgpuvblhz` 解析。旧的
  `lilu_get_boot_args` `char[]` 数字扫描把二进制整数 119854 当作字节
  `2E D4 01 00` 读取并得到 0；改为
  `rbgpu_boot_argn_u32("rbgpuvblhz", 20000, 400000, ...)`，`vbl_mhz_arg`
  现在发布接受或拒绝的值。
- `tools/hosttest/cursor_test.c`：新增 2560x1600、1080p、无光标、已无冲突用例。

## 4. 验收结果（实测证据）

构建与静态检查：

- `make hosttest`：全部通过；对 `rb_aty_offset_above` 做破坏性验证时 4 项检查失败，
  恢复后重新通过。
- `make plugin RELEASE=1`：UUID `B9701E1A-2F8B-317B-9D62-99A8FCCDF4D9`；
  `kmutil libraries -p` 从 `SystemKernelExtensions.kc` 取到 0 项；
  `grep -c IOGraphicsFamily src/plugin/Info.plist` = 0。
- `make fbkext`：UUID `9E0DABB1-F97C-3906-B7A4-FA6A864B2CE7`。

用户安装并重启成功，进入桌面。实际生效 boot-args：

```text
alcid=15 keepsyms=1 -lilubetaall -amfipassbeta wujiexhci=1 revpatch=cpuname,sbvmm,asset,pci rbgpuvblhz=119854 bt_pcie_srs=1 bt-transport-override=0
```

（无 `rbgpufbatymb`，无 `-rbgpunofbcursor`。）

加载与运行时读数：

- plugin UUID 已加载：`B9701E1A-2F8B-317B-9D62-99A8FCCDF4D9`
- fb UUID 已加载：`9E0DABB1-F97C-3906-B7A4-FA6A864B2CE7`
- `RBFBAtyArmed=Yes`，`RBFBAtyOffsetMB=17`，`RBFBAtySize=16384000`，
  `RBFBAtyResvEnd=17825792`，`RBFBAtyShifted=Yes`
- `RBFBHubpOrig=1047972020224`（`0xF400000000`），`RBFBAmtrSets=6455`，
  `RBFBHubpWrites=6457`
- `RBFBCurState="on=1 reserved=1 live=1 why=0 images=291 written=291 refused=0 states=5164 cls=64 sig=e911fc0e sig_changes=0"`
- `RBFBCurPipe0="ctl=03000301 addr=01040000 hi=f4 size=00400040 pos=0700030e hot=00000000 dst=a0 set=300 ttu0=00000000 ttu1=00000000 cnvc=000000b5 hubp=100e1000"`
- `vbl_mhz=119854`，`vbl_mhz_arg=119854`，`vblp_us=8343`，`vblp_us=0x2097`
- `resv_perm=17825792`；`ax0_fi340=17825792`，`ax0_fi348=16384000`，`ax0_fi34c=16384000`
- `system_profiler`：AMD Radeon 680M，Metal 3，2560 x 1600，
  UI looks like 2560 x 1600 @ 120.00Hz，Main Display Yes，Online Yes，
  Connection Type Internal。
- `plugin_check`：sentinel cleared，所展示的启动中没有 panic / gpuRestart 证据。

## 5. 是否解决问题（明确 yes/no + remaining note）

**Yes，问题已解决。** 不添加 `rbgpufbatymb` 或 `-rbgpunofbcursor`，仅用修复后的
kext 即可进入桌面；ATY 窗口自动移到 17 MiB，主平面与光标平面均正常工作。

剩余说明（cosmetic）：Apple logo 阶段约 1 秒的横向亮线，是已知的 DMCUB 区域
位于 9 MiB，仍落在 `0xFA0000` 启动画面范围内造成的；该现象为外观问题，
本次改动未修复它。

## 6. 追溯信息（branch, commit, artifacts, files changed）

- 分支：`wujie14-680m`
- commit：`c223d6f`（`c223d6f25e2186ecb772fe8aeba0d8ef4359872c`），
  标题 `3bnd-hn: fix WUJIE 14 cursor/ATY VRAM overlap and rbgpuvblhz parsing`
- 构建产物：
  - plugin：`RembrandtGPU.kext`，UUID `B9701E1A-2F8B-317B-9D62-99A8FCCDF4D9`
  - framebuffer：`RBAMDFramebuffer.kext`，UUID `9E0DABB1-F97C-3906-B7A4-FA6A864B2CE7`
- commit 修改文件：
  - `docs/JOURNAL.md`
  - `src/common/rb_cursor.h`
  - `src/fbkext/RBAMDFramebuffer.cpp`
  - `src/plugin/kern_start.cpp`
  - `tools/hosttest/cursor_test.c`
- 本报告文件：`docs/local/3bnd-hn-wujie14-680m-acceptance.md`（未提交）

## 7. 总指挥验收签名（2026-12-25）

### 7.1 严格验收核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 分支与提交范围 | `wujie14-680m`，`c223d6f`；仅 `rb_cursor.h`、`RBAMDFramebuffer.cpp`、`kern_start.cpp`、`cursor_test.c`、`JOURNAL.md` 五文件，未见越界改动 | 通过 |
| 构建/静态验收 | `make hosttest` 全通过；break-it 使 4 项 cursor 检查失败，恢复后复跑通过；`make plugin RELEASE=1` 成功且 `kmutil libraries -p` 的 `SystemKernelExtensions.kc` 计数为 0，`IOGraphicsFamily` 计数为 0；`make fbkext` 成功 | 通过 |
| 产物一致性 | plugin UUID `B9701E1A-2F8B-317B-9D62-99A8FCCDF4D9`、fb UUID `9E0DABB1-F97C-3906-B7A4-FA6A864B2CE7`，实机 `plugin_check` 与 AuxKC 读数均与之相同 | 通过 |
| 故障根因闭环 | `RBFBAtyOffsetMB=17`、`RBFBAtyResvEnd=17825792`、`RBFBAtyShifted=Yes`；默认配置下 `ATY,fb_offset` 已避开 17 MiB 预留，`RBFBAmtrSets=6455`、`RBFBHubpWrites=6457`，主平面接管 | 通过 |
| 光标与 VBL | 未加任何 workaround boot-arg；`RBFBCurState reserved=1 live=1`、`RBFBCurPipe0` 正常；`vbl_mhz_arg=119854`、`vbl_mhz=119854`、`vblp_us=8343`，解析修复生效 | 通过 |
| 用户观测闭环 | `system_profiler` 显示 AMD Radeon 680M、Metal 3、2560×1600 @ 120.00Hz、Main Display、Online | 通过 |
| 遗留项分类 | 启动约 1 秒横向亮线归属已知 DMCUB 9 MiB 位于 0xFA0000 启动画面内，属 cosmetic；本次不冒充已修复 | 接受为遗留项 |

### 7.2 验收结论

**通过。** 3bnd-hn 针对 WUJIE 14 的默认路径修复已闭环：不加 `rbgpufbatymb`、
不加 `-rbgpunofbcursor` 即进入桌面，主平面、硬件光标与 VBL 频率全部符合预期；
无阻塞性残留。仅保留已明确归类的启动 1 秒亮线外观项。

**总指挥签名：Particle-1（总指挥） 2026-12-25**
