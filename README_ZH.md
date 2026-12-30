# 小米 Redmi Book 16 2024（`TM2305`）黑苹果 OpenCore EFI

[English](README.md) | **简体中文**

适用于 **小米 Redmi Book 16 2024**（`TM2305`，Intel 第 13 代酷睿 i5-13500H，Intel Iris Xe 核显）的 OpenCore `1.0.8` 引导配置，已验证运行 **macOS 26.7.3（Tahoe，Build `25G342`）**。

> **使用前必读**：本仓库中的 `EFI/OC/config.plist` 已对苹果三码（`MLB`、`ROM`、`SystemSerialNumber`、`SystemUUID`）做脱敏占位处理。使用前请务必通过 [GenSMBIOS](https://github.com/corpnewt/GenSMBIOS) 为 `MacBookPro16,2` 生成并填入你自己的三码！

---

## 硬件配置

| 组件 | 型号与规格 |
| :--- | :--- |
| **机型** | 小米 Redmi Book 16 2024（`TM2305`） |
| **处理器** | Intel Core i5-13500H（第 13 代 Raptor Lake-H，4P + 8E，12 核 16 线程） |
| **核显** | Intel Iris Xe Graphics（`8086:A7A0`，80 EU，BIOS DVMT 锁死 60 MB） |
| **屏幕** | 16 英寸 `2560 × 1600` eDP（原生 **120 Hz + 10 bpc + 5 档 2x Retina HiDPI** 已验证） |
| **内存** | 16 GB LPDDR5 |
| **无线网卡与蓝牙** | Intel AX211（`8086:51F1` Wi-Fi + `8087:0033` 蓝牙，挂载于 USB `HS07`） |
| **触摸板** | 汇顶 Goodix `GXT7863`（`0x27C6:0x01E0`，I2C-HID 于 `I2C0 8086:51E8`，`GPI0 INTC1055`） |
| **声卡** | Realtek ALC（`DeviceProperties` 注入 `layout-id=13` + `AppleALC` + `SimpleHDA`） |
| **SMBIOS** | `MacBookPro16,2`（`Mac-5F9802EFE386AA28`，`CustomSMBIOSGuid=true` / `UpdateSMBIOSMode=Custom` 隔离 Windows 双系统） |
| **引导与系统** | OpenCore `1.0.8` · macOS `26.7.3`（Darwin `25.6.0`） |

---

## BIOS 设置

| 选项 | 推荐值 | 说明 |
| :--- | :--- | :--- |
| **Secure Boot** | `Disabled` | 必须关闭，否则无法引导 OpenCore |
| **Fast Boot** | `Disabled` | 建议关闭，避免 USB 与引导设备初始化不完整 |
| **VT-d / IOMMU** | 保持默认 | 当前 EFI 默认 `DisableIoMapper = true` 且禁用 `DMAR.aml` 与 `Drop DMAR Table`，无需在 BIOS 中改动 |
| **DVMT Pre-Allocated** | 锁死 `60 MB` | 本机 BIOS 物理锁死且无解锁项，已由 `-igfxdvmt`、`framebuffer-stolenmem=0000C003` 与 5 合 1 `WhateverXe` 完整适配 |

---

## 功能状态

| 功能 | 状态 | 说明 |
| :--- | :---: | :--- |
| **Intel Iris Xe 核显加速** | ✅ 正常 | 自定义构建 `WhateverXe 0.8.7`（[Mou7s/WhateverXe](https://github.com/Mou7s/WhateverXe)：`local/redmibook-combined` —— `feat/wex-noccs` + `fix/display13-wake-gate` + `fix/display13-edp-warm-reboot` + `fix/display13-hidpi-wm` + `fix/display13-scaler-cdclk` + WebKit Metal `CS` 白名单 + RCS0 复位/限流/`FF_MODE2` 修复 + `Wa_14010919138` + `CSB12-intake` 防死机修复，配套 `WhateverXe Graphics 0.4.6`）+ `AMFIAnchor 0.1.2` / `AMFIAnchorInjector`（`1536 MB`、Metal 2、99.7% RC6，启动参数 `-allow3d -disablegfxfirmware -igfxdvmt -wex-noccs -wex-rcs-wa lilucpu=17`，修复 Safari WebKit Metal 加速、`Signature 803` RCS0 `ConstCacheInv` 挂死、`GPURestart` 后卡顿、`CSB12-intake` 内核 Panic 与 Electron/Skia Graphite 卡死，关联上游 [WhateverXe#200](https://github.com/b00t0x/WhateverXe/issues/200) / [#252](https://github.com/b00t0x/WhateverXe/issues/252) / [#297](https://github.com/b00t0x/WhateverXe/issues/297) / [#304](https://github.com/b00t0x/WhateverXe/issues/304)） |
| **原生 120 Hz / 10 bpc / HiDPI** | ✅ 正常 | 配合 [`Extras/DisplayVendorID-9e5/DisplayProductID-c5d`](Extras/DisplayVendorID-9e5/DisplayProductID-c5d) 与 `fix/display13-scaler-cdclk`，支持原生 **`2560 × 1600 @ 120 Hz` + 10 bpc 色深 + 5 档 2x Retina HiDPI**；在 60 MB 锁死 DVMT 下已实测 `1440 × 900 @ 120 Hz` 零闪屏重启 |
| **CPU 电源管理、调度与传感器** | ✅ 正常 | 原生 XCPM（`SSDT-PLUG-ALT`）+ `HybridPM.kext`（`hpmpl1=47`，修复 13 代 P 核 HWP 78.7 MHz 换算、设置 `EPP=64`、关闭节能睿频 `MSR 0x1FC`、开启自主升频 `hwpauto` 及 C8/C10，并解锁 `MSR 0x610` + `MCHBAR 0x59A0` PL1/PL2）+ **`PMProbe.kext` v1.1.0**（开机自动解锁 `MSR 0x65C` `PSys` 整机平台功率墙：`45W/56.25W → 90W/100W`，并提供实时 `debug.pmprobe.*` 寄存器诊断）+ `SSDT-PERF.aml`（插电自动写 `H_EC.STNM=4` / 47W，拔电切静谧模式 `STNM=2` / 20W）+ `CpuTopologyRebuild 2.0.2` + `CpuTscSync` + `SMCProcessor 1.3.8`（`lilucpu=17`）。16 进程满载爆发可达 **55.65 W**，长时持续 **45.2–48.2 W**（仅受 `CPU LIMIT THERMAL` 物理散热上限约束） |
| **触摸板（原生 GPIO 中断）** | ✅ 正常 | 自定义修复版 `VoodooI2C` + `VoodooGPIO`（已提交上游 [VoodooGPIO#23](https://github.com/VoodooI2C/VoodooGPIO/pull/23)）+ `VoodooI2CHID 476c90a`，静止 0 中断 |
| **Intel AX211 蓝牙** | ✅ 正常 | `IntelBluetoothFirmware 2.5.3` + `IntelBTPatcher 2.5.3` + `BlueToolFixup 2.7.2`（`Transport: USB`） |
| **Intel AX211 Wi-Fi** | ✅ 正常 | `itlwm 2.3.0` + [HeliPort](https://github.com/OpenIntelWireless/HeliPort/releases) |
| **声卡 / 扬声器 / 麦克风** | ✅ 正常 | `AppleALC 1.9.8`（`layout-id=13`）+ `SimpleHDA 1.0.2` |
| **电池电量 / 背光 / 快捷键** | ✅ 正常 | `VirtualSMC` + `SMCBatteryManager` + `ECEnabler` + `SSDT-BATC`（`BAT0._BIX → XBIX`，在 macOS 下读取 EC 真实 `BTCC` 寄存器并在 `0xFFFF` 时回退为 `0`，修复 `CycleCount = 65535` 导致的「建议维修」误报）+ `BrightnessKeys` + 原生 `AppleBacklightDisplay`（`SSDT-PNLF` 位于 `Scope (\_SB)`、`_UID=19`，配合 `WhateverXeBacklightProfile` 注入 `F19T0c5d` 16-bit PWM 曲线） |
| **USB 定制** | ✅ 正常 | `USBToolBox` + `UTBMap`（内建蓝牙 `HS07` 已设为 `255`） |
| **NVMe 功耗优化** | ✅ 正常 | `NVMeFix 1.1.3` |
| **图形化引导菜单** | ✅ 正常 | `OpenCanopy 1.0.8` + `Acidanthera\GoldenGate` 2x HiDPI 主题（按空格键展开辅助项） |
| **macOS 热重启** | ✅ 正常 | `FACP 0xB2 → 0xCF9/0x0E` FULL_RST + `SetupVirtualMap=true` + `display13BootPanelPowerCycle`（macOS 内部重启可直接正常进桌面） |
| **息屏唤醒** | ⚠️ 间歇失效 | 锁屏后可能黑屏，临时规避方法见第 5 节 |
| **系统休眠（S0ix）** | ⚠️ 受限 | 13 代轻薄本仅支持 S0ix（Modern Standby），无传统 S3 深度睡眠，建议按下方命令禁用系统休眠和自动息屏 |

---

## 快速上手与安装后配置

### 1. 填入 SMBIOS 三码

使用 [GenSMBIOS](https://github.com/corpnewt/GenSMBIOS) 为 **`MacBookPro16,2`** 生成三码，并填入 `EFI/OC/config.plist` → `PlatformInfo` → `Generic` 下的 `MLB`、`ROM`、`SystemSerialNumber` 与 `SystemUUID`。

### 2. 开启原生 120 Hz + 10 bpc + 5 档 2x Retina HiDPI

本机 BIOS 物理 DVMT 锁死在 **60 MB**，必须保留 `-igfxdvmt` 与 `framebuffer-stolenmem=0000C003`。借助 `WhateverXe 0.8.7` 中的 `fix/display13-hidpi-wm` 与 `fix/display13-scaler-cdclk`，即使在原厂 60 MB 锁死 DVMT 下，也能原生输出 **`2560 × 1600 @ 120 Hz`、10 bpc 色深** 以及 5 档 2x Retina HiDPI（`1024 × 640`、`1280 × 800`、`1440 × 900`、`1600 × 1000`、`1680 × 1050`），且 `1440 × 900 @ 120 Hz` 零闪屏重启已验证。

在仓库根目录执行以下一行命令安装显示器覆盖文件 [`Extras/DisplayVendorID-9e5/DisplayProductID-c5d`](Extras/DisplayVendorID-9e5/DisplayProductID-c5d) 并启用 HiDPI，重启后在 **系统设置 → 显示器** 中选择刷新率（`120 赫兹`）与缩放档位：

```bash
sudo mkdir -p /Library/Displays/Contents/Resources/Overrides/DisplayVendorID-9e5 && sudo cp Extras/DisplayVendorID-9e5/DisplayProductID-c5d /Library/Displays/Contents/Resources/Overrides/DisplayVendorID-9e5/ && sudo defaults write /Library/Preferences/com.apple.windowserver DisplayResolutionEnabled -bool true
```

### 3. 安装 Wi-Fi 客户端（HeliPort）

本 EFI 使用 `itlwm 2.3.0` 驱动 Intel AX211 无线网卡。进入 macOS 后请下载安装 [HeliPort](https://github.com/OpenIntelWireless/HeliPort/releases) 连接 Wi-Fi，建议在菜单中勾选开机自启。

> 受限于 Intel 无线网卡与 `itlwm` 方案，不支持苹果原生隔空投送（AirDrop）、接力（Handoff）等连续互通功能。

### 4. 触摸板实体按压设置

`VoodooInput 1.1.7` 模拟 Magic Trackpad 2 实体按压时固定上报 `Pressure = 120`。在 macOS 26 下，请前往 **系统设置 → 触控板 → 光标与点按**，将 **「点按」力度调为「轻」**（`Light`），即可 100% 稳定触发实体按压左键；同时也建议开启「轻点来点按」。

### 5. 系统休眠与省电设置（S0ix）

这台机器支持 S0ix，缺少传统 S3 睡眠。为降低黑屏风险，可关闭系统休眠和空闲息屏。macOS 的锁屏界面另有 30 秒关屏计时器，即使设置了 `displaysleep 0` 也可能触发。

```bash
sudo pmset -a disablesleep 1 sleep 0 hibernatemode 0 standby 0 powernap 0 proximitywake 0 tcpkeepalive 0 womp 0
sudo pmset -b displaysleep 0 lowpowermode 1
sudo pmset -c displaysleep 0
```


如需阻止锁屏计时器关屏，在仓库根目录执行 `bash tools/lock-display-guard/manage.sh install`（需要 Xcode 命令行工具）。当前用户登录后工具自动运行，锁屏时请求保持亮屏，解锁时释放。锁屏期间耗电会增加。此方法无法修复驱动唤醒故障，也不保证合盖或手动息屏后能恢复。执行 `bash tools/lock-display-guard/manage.sh uninstall` 可移除工具，保留原有 `pmset` 设置。
### 6. 解决约 1 小时后界面卡顿（禁用 `mediaanalysisd`）

如果使用约 1 小时后出现持续性界面卡顿（切换显示器分辨率后可临时恢复流畅），原因在于 macOS 后台媒体/照片分析进程（`mediaanalysisd` / `photoanalysisd`）在 `WhateverXe` 下反复触发 Metal/IGC 着色器编译失败，进而引发 `WAIT_ON_SCANLINE` `GPURestart`；核显重置后不会重新初始化 `IOAccelDisplayPipe`，导致显示管线处于降级状态，直到切换分辨率触发 modeset 才恢复。**`1440 × 900 @ 120 Hz` 本身无需降级。**

可通过禁用这两个用户级 LaunchAgent 彻底规避（完全可逆，无需修改 SIP 或系统卷）：

```bash
launchctl bootout gui/$(id -u) /System/Library/LaunchAgents/com.apple.mediaanalysisd.plist 2>/dev/null; launchctl disable gui/$(id -u)/com.apple.mediaanalysisd
launchctl bootout gui/$(id -u) /System/Library/LaunchAgents/com.apple.photoanalysisd.plist 2>/dev/null; launchctl disable gui/$(id -u)/com.apple.photoanalysisd
```

如需恢复，执行以下命令即可：

```bash
launchctl enable gui/$(id -u)/com.apple.mediaanalysisd && launchctl bootstrap gui/$(id -u) /System/Library/LaunchAgents/com.apple.mediaanalysisd.plist
launchctl enable gui/$(id -u)/com.apple.photoanalysisd && launchctl bootstrap gui/$(id -u) /System/Library/LaunchAgents/com.apple.photoanalysisd.plist
```

### 7. 解锁 Safari 原生 120 Hz 网页动画

更新版 `WhateverXe 0.8.7` 已修复 `com.apple.WebKit.GPU` 加载 `AppleIntelTGLGraphicsMTLDriver`（及 `@loader_path/CS`）被沙盒拦截的问题，恢复 Safari 完整 Metal 硬件加速（Canvas、WebGL、WebGPU、CSS 合成）。由于 Safari 在 120 Hz 屏幕上默认开启 60 fps 帧率限制，可在 **Safari → 设置 → 功能标志** 中取消勾选 **Prefer Page Rendering Updates near 60fps** 并重启 Safari，以解锁原生 120 Hz 滚动与动画。

---

## 注意事项与避坑指南

1. **SIP 状态（`csr-active-config = 0x803`）**
   * `NVRAM` 中 `csr-active-config` 默认为 `03080000`（`0x803`），即部分关闭 SIP（允许加载未签名 AuxKC 驱动与系统卷补丁），为 `WhateverXe Graphics`（`/Library/Extensions` 与 `/Library/GPUBundles`）正常工作所需。
   * `SimpleHDA 1.0.2` 采用纯内存动态链接（仅依赖 `DisableLinkeditJettison = true`），本身不依赖降低 SIP。
2. **`AMFIAnchor` 与 `AMFIAnchorInjector`（`MaxKernel` 限制）**
   * 两者用于注入 `b00t0x` 代码签名信任锚点，使 `WhateverXe` 用户态 Metal/GPU 组件在 macOS 26 下通过 AMFI 校验。
   * `config.plist` 中已设置 `MaxKernel = 25.99.99`（仅在 macOS 26 / Darwin 25 生效）。**跨大版本升级（如 macOS 27 / Darwin 26+）前请留意更新**，否则它们会自动停止加载并导致核显加速失效。
3. **`LauncherOption = Full`（主板 NVRAM 启动项）**
   * `Misc → Boot → LauncherOption` 默认设为 `Full`，适合安装在内置硬盘 EFI 分区做双系统时防止 Windows 抢占引导项。
   * **若仅使用 U 盘临时测试且不想向主板 NVRAM 写入 `OpenCore` 启动项，请先将其改为 `Disabled`**。
4. **休眠态 `DMAR.aml`（切勿单独启用）**
   * `EFI/OC/ACPI/DMAR.aml` 与 `ACPI → Delete → Drop DMAR Table` 默认均处于禁用状态，且 `Kernel → Quirks → DisableIoMapper = true`。
   * **切勿单独勾选 `DMAR.aml`**；如需尝试开启 VT-d，必须同步启用 `Drop DMAR Table`、启用 `DMAR.aml` 并关闭 `DisableIoMapper`，且需注意 `DMAR.aml` 中的 `DRHD#0`（`00:02.0` 核显）可能与 `WhateverXe` 存在兼容性风险。
5. **关机、重启与双系统切换**
   * **macOS 内部热重启已正常工作**，可直接在 macOS 菜单中点击「重新启动」。
   * **Windows → macOS 跨系统切换仍建议冷启动（S5 断电）**：从 Windows 切回 macOS 时，建议关机断电 5~10 秒再开机，以彻底复位 Intel AX211 蓝牙固件状态。
6. **性能释放与电源适配器要求（100W PD / `Fn + K` 无效）**
   * **满血 45–55W 释放必须使用 100W（20V 5A）PD 电源与 5A E-Marker 线**（且不要经扩展坞或多口分流）。接入 **≤65W**（如 45W / 65W）充电器时，即便 `MSR 0x610`、`MCHBAR 0x59A0` 与 `MSR 0x65C` 均已解锁，主板 EC 仍会在硬件层常驻拉高 `MSR 0x64F` 的 `OTHER`（`powermetrics` 显示 `CPU/GPU LIMIT ICCMAX/PL4/OTHER`，`sysctl debug.pmprobe.msr_64f` 即使空载也显示 `active=[OTHER]`），将 CPU 封装功耗强制限制在 **~20–22W**；这是 EC 固件的硬件保护机制，并非 `HybridPM` / `PMProbe` 失效，换回 100W 电源即可自动解除。
   * **macOS 下 `Fn + K` 性能模式快捷键无效**（依赖 Windows 小米 WMI 驱动）。插拔电源与唤醒后的 EC 档位切换已完全由 `SSDT-PERF.aml`（hook `H_EC._REG` / `H_EC._Q0A` / `_WAK`）自动写入 `H_EC.STNM` 接管，无需也不能通过 `Fn + K` 切换。

---

## 更新日志

### v1.3.4
* **解锁 `MSR 0x65C`（`PSys`）整机平台功率墙（`PMProbe.kext` v1.1.0）**：定位到此前满载回落至 `24.9–26.8 W`（`CPU LIMIT PL1`）的真正根因并非 `MSR 0x610` / `MCHBAR 0x59A0` 被覆盖，而是未解锁的 **`MSR 0x65C`（`PSys` 整机平台功率墙）** 默认限制在 **`PL1 = 45 W / PL2 = 56.25 W`**（扣除整机其他组件与 VRM 损耗后，留给 CPU 封装仅 ~25 W / ~34 W）。新增纯 `IOService` 的 `EFI/OC/Kexts/PMProbe.kext`（源码位于 `tools/pm-probe/`），开机自动将 `MSR 0x65C` 解锁至 **`PL1 = 90 W / PL2 = 100 W`**（匹配 100 W 20V 5A 电源，支持 `pmppsys=<W>` / `-pmpnoauto`），并提供实时无缓存的 `debug.pmprobe.*` 寄存器读取与调节接口。
* **实测验证**：16 进程满载由 `24.9–26.8 W`（`CPU LIMIT PL1`）提升至仅解 `PL1` 时的 `33.4–34.7 W`（`CPU LIMIT PL2_PL3`），再到 `PL1+PL2` 全解后的 **爆发 `55.65 W` / 持续 `45.2–48.2 W`**，`PL1` 与 `PL2_PL3` 限制完全消失，仅剩 **`CPU LIMIT THERMAL`**（物理散热墙）。
* **USB 休眠与工具更新**：`boot-args` 切换为 `hpmcamidle=5000 hpmbtidle=10000`（移除 `-hpmusboff`），更新 `UTBMap.kext`，并收录 `tools/lid-pseudo-sleep/`。

### v1.3.3
* **13 代混合架构性能释放优化（`HybridPM.kext` + `hpmpl1=47 -hpmusboff`）**：集成自定义编译版 `HybridPM.kext`（基于 `Thatisjigen/HybridPM` / `JulioNectar` XE-PM，补充 `MSR 0x610` + `MCHBAR 0x59A0` PL1/PL2 解锁与实时 `debug.hybridpm.pl1_w` / `msr_pl1_*` 诊断项），修复 Apple XCPM 与 13 代 P 核的 100 MHz vs 78.7 MHz HWP 换算偏差，设置 `EPP = 64`、关闭节能睿频（`MSR 0x1FC[19]`）、启用自主 HWP 升频与 C8/C10，并加 `-hpmusboff` 避免干扰蓝牙/摄像头。实测 16 线程 AVX2/FMA 满载由原生 `26.5 W / 2.40 GHz` 提升至 **`39 W / 3.44 GHz`**（受无 Windows DPTF 时主板 EC PECI 硬件墙限制，10 秒后稳态维持在 **`29–30 W / 3.05 GHz`**，全核频率提升 +27% ~ +43%）。
* **插拔电源自动性能/静谧切换（`SSDT-PERF.aml`）**：新增 `EFI/OC/ACPI/SSDT-PERF.aml` 与 3 条仅作用于 `DSDT` 的重命名补丁（`H_EC._REG → XREG`、`H_EC._Q0A → XQ0A`、`_WAK → XWAK`），在 macOS（`_OSI("Darwin")`）下自动按 `H_EC.ACIN` 切换：插电写 `STNM = 4`（全速极速档）+ `PPL1 = 47W`，拔电切 `STNM = 2`（静谧模式）+ `PPL1 = 20W`，双系统 Windows 完全隔离不受影响。

### v1.3.2
* **Safari WebKit Metal 硬件加速修复（`WhateverXe 0.8.7`）**：在 `kern_xe_data_policy.hpp` 的 `Client::WebKitGPU` 白名单中补齐 `AppleIntelTGLGraphicsMTLDriver.bundle/Contents/MacOS/CS`，修复 `com.apple.WebKit.GPU` 加载 `AppleIntelTGLGraphicsMTLDriver` 被沙盒拦截导致无 Metal 设备的问题，恢复 Safari 完整 GPU 硬件加速。
* **GPU 复位后持续卡顿修复（`WhateverXe 0.8.7`）**：将 `kern_tgl_recovery.hpp` 的有界单次 stamp 校验扩展至 `RCS0`（`engine == 0`）并清零 `affected+0x17C`；在 `wrapTGLCSBReset` 中于 `GDRST` 后补写 `FF_MODE2`（`0x6604 = 0xE0040000`），并清零 `IGHwCsStatsTracker::LastContextRunTimeNS[0..3]`，消除长时间挂起后 `IGScheduler5::verifyThrottling` 残留导致的持续限流卡顿。
* **`CSB12-intake error=4` 内核 Panic 修复（`WhateverXe 0.8.7`）**：在 `wrapTGLCSBProcess` 中为罕见的 Gen12 同上下文 `!newQueue && detail == 0` 硬件 CSB 事件增加基于实时 bank 状态的安全分发（取代直接 `PANIC`），并暴露 `TGLCSB12SameCtxLive` IORegistry 计数器。
* **`Signature 803` 硬件 WA 与挂起采样修复（`WhateverXe 0.8.7`）**：启用原生 `Wa_14010919138`（`GEN7_FF_THREAD_MODE` `0x20A0[19]`，复位自动保留），解锁 A7A0 上的 `TGLSubmitHistoryReady`，修复 `kern_tgl_hang_detail.hpp` 的 `0x18800101`/`0x18900101` BBS 匹配与向 `tail` 前向扫描，并新增默认关闭的 `-wex-rcs-wa=<mask>` 调试参数。

### v1.3.1
* **电池循环计数修复（`SSDT-BATC.aml`）**：新增 `EFI/OC/ACPI/SSDT-BATC.aml` 并配合 `ACPI → Patch` 重命名（`BAT0._BIX → XBIX`），在 macOS 下直接读取 EC 真实 `BTCC` 寄存器（并在异常值 `0xFFFF` 时回退为 `0`），彻底修复 `CycleCount = 65535` 与系统「建议维修」误报。
* **CPU 传感器启用（`lilucpu=17`）**：在 `boot-args` 中加入 `lilucpu=17`，使 `SMCProcessor 1.3.8` 正确识别 i5-13500H（`0xBA` Raptor Lake-H）CPUID，恢复 CPU 温度、功耗与电压传感器读数。

---

## 致谢与上游贡献

* [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg)、[Lilu](https://github.com/acidanthera/Lilu)、[VirtualSMC](https://github.com/acidanthera/VirtualSMC)、[AppleALC](https://github.com/acidanthera/AppleALC)、[BrcmPatchRAM](https://github.com/acidanthera/BrcmPatchRAM)、[NVMeFix](https://github.com/acidanthera/NVMeFix)
* [WhateverXe](https://github.com/b00t0x/WhateverXe)、`AMFIAnchor` 与 `CpuTopologyRebuild`（`b00t0x`）—— 本仓库集成来自 [Mou7s/WhateverXe](https://github.com/Mou7s/WhateverXe) 的 5 合 1 自定义构建（[`feat/wex-noccs`](https://github.com/Mou7s/WhateverXe/tree/feat/wex-noccs)、[`fix/display13-wake-gate`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-wake-gate)、[`fix/display13-edp-warm-reboot`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-edp-warm-reboot)、[`fix/display13-hidpi-wm`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-hidpi-wm)、[`fix/display13-scaler-cdclk`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-scaler-cdclk)），解决上游 [WhateverXe#200](https://github.com/b00t0x/WhateverXe/issues/200)、[#252](https://github.com/b00t0x/WhateverXe/issues/252) [#297](https://github.com/b00t0x/WhateverXe/issues/297)（感谢 [coolchenK/WhateverXe](https://github.com/coolchenK/WhateverXe)）与 [#304](https://github.com/b00t0x/WhateverXe/issues/304)
* `SimpleHDA`（`laobamac`）—— 配合 `AppleALC` 在 macOS 26（Tahoe）下恢复 HDA 音频
* [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) 与 [VoodooGPIO](https://github.com/VoodooI2C/VoodooGPIO) —— 含电平触发中断风暴修复（[VoodooI2C#595](https://github.com/VoodooI2C/VoodooI2C/pull/595) 与 [VoodooGPIO#23](https://github.com/VoodooI2C/VoodooGPIO/pull/23)）及 `VoodooI2CHID 476c90a`（#81 + #82）
* [lshbluesky/IntelBluetoothFirmware](https://github.com/lshbluesky/IntelBluetoothFirmware)（v2.5.3 Tahoe 支持）与 [OpenIntelWireless/itlwm](https://github.com/OpenIntelWireless/itlwm) / [HeliPort](https://github.com/OpenIntelWireless/HeliPort)
* [Thatisjigen/HybridPM](https://github.com/Thatisjigen/HybridPM) 与 [JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe)（XE-PM / `HybridPM.kext`，基于 TSNPL-1.0 非营利许可分发与归属）
