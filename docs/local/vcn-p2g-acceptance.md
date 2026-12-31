# VCN Phase 2g 检查验收报告（vcn-p2g）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `903f975`，检查提交 `0852bda`。
> 日期：2026-12-31。结论：**检查报告验收通过；AVD 列表为空的根因是 AppleGVA 的 board-id 门（本机 Mac-5F9802EFE386AA28 不在硬编码 AMD 白名单，且 gvaForceAMD* 未设）。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码改动 | 通过：`0852bda` 仅 `docs/JOURNAL.md` |
| 只读静态/日志分析 | 通过 |
| 未越界/未提交用户文件 | 通过 |

## 2. 根因核对

- `0x7ffa43422140` 是 AVD 节点链表头；`AVDLoadAllGPUAccelerators`（0x7ffa0c5ed50a）
  按 `IOGVACodec`/`IODVDBundleName`/`IOVARendererID` 枚举节点并 dlopen VA2；本机节点满足
  （`AMDVCN2` / `AMDRadeonVADriver2` / `0x1020004`）。
- `AVDGetGPUAccelerators`（0x7ffa0c5ecbac）返回前对 AMD 数组做 board-id 门：硬编码
  `Mac-F60DEB81FF30ACF6`、`Mac-7BA5B2D9E42DDD94`、`Mac-27AD2F918AE68F61`；本机
  `board-id=Mac-5F9802EFE386AA28` 不命中，`com.apple.AppleGVA` 域不存在，四个
  `gvaForceAMD*`（`gvaForceAMDAVCDecode`/`gvaForceAMDAVCEncode`/`gvaForceAMDHEVCDecode`/
  `gvaForceAMDKE`）均未设 → 返回空 vector。
- `AVDCreateGPUAccelerators` 0x7ffa0c5ed07b 判空 → 错误串 → 返回 0xa。本 boot 有 6 条该错误、
  无 `AVDGetGPUAccelerators, no plugin`（同级别）→ 支持“列表存在、被 board-id 门丢弃”。

## 3. 下一步（低风险用户实验，无新代码/无重启）

```sh
defaults write com.apple.AppleGVA gvaForceAMDAVCDecode -bool true
defaults write com.apple.AppleGVA gvaForceAMDHEVCDecode -bool true
./build/out/vtdec
sleep 2
ioreg -rc RembrandtGPUPeer | grep -aoE '"vcnst_[a-z0-9_]+" ?= ?[0-9]+' | sort -u
# 回滚：
defaults delete com.apple.AppleGVA gvaForceAMDAVCDecode
defaults delete com.apple.AppleGVA gvaForceAMDHEVCDecode
```

判读：`vtdec` 是否 `OK`（帧输出/校验一致）或 session err 是否变化；`vcnst_verdict` 是否离开 1、
状态寄存器是否离开全 1（VCN 上电）；污染性：`defaults` 仅当前用户，可 `defaults delete`。
若 force 路线失败，再考虑新代码（board-id 门补丁或 SMBIOS 白名单，需批准）。

## 4. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
