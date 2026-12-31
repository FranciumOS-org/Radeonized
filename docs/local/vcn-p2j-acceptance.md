# VCN Phase 2j 验收报告（vcn-p2j）— 构建通过，实机待验证

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`。基线 `49c9046`，提交 `db9bd10`。
> 日期：2026-12-31。结论：**shim 实现/构建验收通过**；实机（XPC 内 patch 是否生效）待用户验证。

## 1. 验收对象

- 报告：`docs/local/vcn-p2j-va2-shim-report.md`（不提交）
- 提交：`db9bd10`（`tools/vashim/`、`Makefile`、`docs/JOURNAL.md`）

## 2. 设计与安全核对

| 检查项 | 结果 |
|---|---|
| GVA 加载协议 | 通过：AppleGVA dlopen `/Library/GPUBundles/<name>.bundle/Contents/MacOS/<name>`，仅 dlsym `AVD_CreateAVDAccelerator` 与 `AVD_DestroyAVDAccelerator` |
| patch 点 | 通过：VA2 base+0xdf2（identify+0x5a）原始 `0f b7 05 cb ab ea 32` → `b8 ff 73 00 00 90 90`（强制 0x73ff → class 10）；写入前校验原始字节；`base = real_create - 0x9e0` |
| 只改进程内内存 | 通过：`mach_vm_protect`（回退 `mprotect`），恢复 R-X；不改磁盘系统文件 |
| 失败安全 | 通过：校验失败/保护失败只记录并原样转发 |
| 未提交二进制/产物 | 通过：`build/vashim` 为 gitignored 产物 |

## 3. 构建验证（总指挥复核）

- `build/vashim/AMDRadeonVADriver2.bundle` 存在，ad-hoc 签名通过（`codesign -dv` 输出 adhoc）。
- 子代理 `make vashim-test`：`vashim: patched=1 base=0x7ffb29b40000 site=0x7ffb29b40df2 ...`；
  `nm -gU` 导出两符号；`/Library/GPUBundles/` 仍空。
- 风险：`VTDecoderXPCService` hardened 可能拒绝写保护（安全降级）；class 10 为 VCN 3.0 代，
  可能不匹配 VCN 3.1.2；偏移仅适用本机 25G429 x86_64（有原始字节 guard）。

## 4. 用户实机步骤（待执行）

```sh
ls -la /Library/GPUBundles/          # 期望空
sudo cp -R build/vashim/AMDRadeonVADriver2.bundle /Library/GPUBundles/
defaults write com.apple.AppleGVA gvaForceAMDAVCDecode -bool true
defaults write com.apple.AppleGVA gvaForceAMDHEVCDecode -bool true
./build/out/vtdec
sleep 2
ioreg -rc RembrandtGPUPeer | grep -aoE '"vcnst_[a-z0-9_]+" ?= ?[0-9]+' | sort -u
/usr/bin/log show --last boot --info --debug --predicate 'process == "VTDecoderXPCService"' | tail -40
# 回滚：
defaults delete com.apple.AppleGVA gvaForceAMDAVCDecode
defaults delete com.apple.AppleGVA gvaForceAMDHEVCDecode
sudo rm -rf /Library/GPUBundles/AMDRadeonVADriver2.bundle
```

判读：日志出现 `vashim: loaded`/`patched=1` → shim 生效；`AVD_api.Create failed err=5` 消失 →
越过白名单；`vtdec` 是否 `OK`/err 变化、`vcnst_verdict` 是否离开 1、状态寄存器是否离开全 1。
回滚后确认 `/Library/GPUBundles/` 恢复为空。

## 5. 结论

- **实现/构建验收通过**；实机判定待用户 §4 结果。

签名：Particle-1（总指挥） 日期：2026-12-31（静态/构建部分）
