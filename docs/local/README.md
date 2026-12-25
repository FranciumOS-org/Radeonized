# 本机专用修改（MECHREVO WUJIE 14 2023 / 7735H / 680M）

> 本目录只属于本地分支 `wujie14-680m`。`main` 跟随 `origin/main`，保持干净；
> 这里的提交、文档与安装步骤均不推送到远端，也不合并回 `main`。

## 1. 机器与面板

- 机型：MECHREVO WUJIE 14 2023。
- CPU：AMD Ryzen 7 7735H；GPU：Radeon 680M（1002:1681 rev 0x06），16 GB 内存，
  2 GB VRAM。
- 系统：macOS Tahoe 26.7.3。
- 内置面板：BOE NE140QDM-NX2，2560x1600 120 Hz eDP；EDID 30x19 cm
  （300x190 mm，约 14.0"）。

## 2. 分支模型、更新流程与 main 保持干净

- `wujie14-680m`：本机唯一工作分支，承载 WUJIE 14 专用修复与验收文档。
- `main`：仅跟随 `origin/main`，不在其上提交本地修改；本地提交不 push 到远端。
- 更新流程建议：
  1. `git fetch origin`，在 `wujie14-680m` 上 rebase/cherry-pick 上游 2.0.1
     更新，解决冲突时保留本目录记录的机器特化改动。
  2. `make hosttest && make fbkext`，核对 UUID 变化。
  3. 由用户（仅用户）执行 `sudo tools/fbinstall.sh` 安装并重启。
  4. 重启后按第 6 节命令核对运行时读数，把新证据写入 `docs/local/`。
- 助手不执行安装、不加载 kext、不改 boot-args、不 sudo、不提交、不推送。

## 3. 文档索引

| 文档 | 说明 |
|---|---|
| `README.md` | 本目录说明：机器、分支流程、索引、变更、证据边界、验证命令与禁止项 |
| `3bnd-hn-wujie14-680m-acceptance.md` | 3bnd-hn 硬件光标/ATY VRAM 重叠修复与 `rbgpuvblhz` 解析修复验收报告 |
| `3bnd-hn-dmub-boot-line-proposal.md` | 启动约 1 秒横向亮线（DMCUB 9 MiB 位于启动画面内）评估：cosmetic，当前不修 |
| `edid-panel-size-2.0.1-plan.md` | 2.0.1 EDID 物理面板尺寸修复方案（14 寸误报 42 寸） |
| `edid-panel-size-2.0.1-acceptance.md` | 2.0.1 EDID 面板尺寸修复方案验收报告 |
| `edid-panel-size-2.0.1-runtime-report.md` | 2.0.1 EDID 面板尺寸修复运行时验证报告（用户实测 + 构建静态检查） |

## 4. 变更列表

| 提交 | 范围 | 代码/测试 | 文档 |
|---|---|---|---|
| `c223d6f` | 3bnd-hn：硬件光标/ATY VRAM 碰撞修复；`rbgpuvblhz` 数值解析修复 | `src/common/rb_cursor.h`（`rb_aty_offset_above`）、`src/fbkext/RBAMDFramebuffer.cpp`（`RBFBAtyResvEnd`/`RBFBAtyShifted`）、`src/plugin/kern_start.cpp`（`rbgpu_boot_argn_u32("rbgpuvblhz", ...)`）、`tools/hosttest/cursor_test.c`、`docs/JOURNAL.md` | `3bnd-hn-wujie14-680m-acceptance.md` |
| `d75cf18` | 3bnd-ho：从 DDC EDID 缓存发布面板物理尺寸（2.0.1） | `src/common/rb_panel.h`（新增）、`src/common/rb_defaults.h`（默认开启 `-rbgpufbpanelsize`）、`src/fbkext/RBAMDFramebuffer.cpp`/`.hpp`（`panelSizeSetup`、`imageWidth`/`imageHeight`、`RBFBPanelSize*`）、`tools/hosttest/panel_test.c`（新增）、`tools/hosttest/defaults_test.c`、`tools/hosttest/hosttest.c`、`Makefile`、`docs/JOURNAL.md` | `edid-panel-size-2.0.1-plan.md`、`edid-panel-size-2.0.1-acceptance.md`、`edid-panel-size-2.0.1-runtime-report.md` |
| `97615d6` | 3bnd-hn 后续：DMCUB 启动亮线评估（仅文档，未改代码） | 无代码改动 | `3bnd-hn-dmub-boot-line-proposal.md` |

说明：`d75cf18` 的 `-rbgpufbpanelsize` 为默认开启，自动派生负 token
`-rbgpunofbpanelsize`；失败模式严格等于修复前的 42 寸回退。未使用硬编码
`kBOE_EDID`。

## 5. 证据边界

- **用户实测**：安装 kext、重启、ioreg / 系统设置 / `CGDisplayScreenSize()` 读数
  均由用户在实机读取；如 `RBFBPanelSizeW=300`、`RBFBPanelSizeH=190`、
  `RBFBPanelSizeWhy=0`、`CGDisplayScreenSize()` 约 300x190 mm、系统设置 14 寸。
- **助手构建/静态检查**：`make hosttest`、break-it、`make fbkext`、UUID 核对、
  源码行号核对由助手在仓库内完成，不代表实机运行。
- 当前仅 WUJIE 14 单机验证；其他面板/EDID 缺失与关闭开关的回退路径仅由
  hosttest 覆盖，未做第二台机器运行时验证。
- 面板尺寸修复只改 `IODisplayModeInformation.imageWidth/imageHeight` 元数据，
  无硬件寄存器写入；HiDPI detailed-timing/scaler 属于独立工作。
- DMCUB 启动亮线仅记录评估，未修复，属 cosmetic。

## 6. 验证命令

构建与静态（助手/本地可运行，不需要 sudo）：

```sh
make hosttest
make fbkext
dwarfdump --uuid build/out/RBAMDFramebuffer.kext/Contents/MacOS/RBAMDFramebuffer
```

安装（仅用户执行）：

```sh
sudo tools/fbinstall.sh
```

重启后运行时检查（仅用户执行）：

```sh
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBAty|RBFBPanelSize|RBFBDDCPhys|RBFBCurState|RBFBAmtrSets|RBFBHubpWrites'
ioreg -l -w0 -c RembrandtGPU | grep -E 'vbl_mhz|vblp_us'
kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc --show-kext-uuids | grep -i RBAMDFramebuffer
swift -e 'import CoreGraphics; print(CGDisplayScreenSize(CGMainDisplayID()))'
```

期望关键读数：`RBFBPanelSizeW=300`、`RBFBPanelSizeH=190`、
`RBFBPanelSizeWhy=0`、`RBFBDDCPhysWcm=30`、`RBFBDDCPhysHcm=19`、
`RBFBCurState` 中 `reserved=1 live=1 refused=0`、`RBFBAmtrSets`/`RBFBHubpWrites`
持续增长、`RBFBAtyShifted=Yes`；AuxKC 内的 UUID 应等于新构建的 fbkext UUID。

## 7. 不要做

- 不要把 `kBOE_EDID` 或任何面板 EDID 常量硬编码进 kext；尺寸只能来自 DDC/EDID
  运行时缓存。
- 不要把面板尺寸元数据与 HiDPI、scaler、detailed timing 混在同一改动里；它们
  是独立工作。
- 不要推送本地提交，也不要修改 `main`；`main` 只跟随 `origin/main`。
- 不要为启动约 1 秒的 cosmetic 亮线随意移动 DMCUB 区域；必须按
  `3bnd-hn-dmub-boot-line-proposal.md` 完成主机测试与多机验证后再立项。
- 不要再依赖已不需要的 boot-arg 规避项（`rbgpufbatymb`、`-rbgpunofbcursor`）；
  默认路径已由 3bnd-hn 修复。
