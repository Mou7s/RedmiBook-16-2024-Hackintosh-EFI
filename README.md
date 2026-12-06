# Xiaomi Redmi Book 16 2024 (`TM2305`) Hackintosh OpenCore EFI

OpenCore `1.0.8` EFI for **Xiaomi Redmi Book 16 2024** (`TM2305`, Intel 13th-gen Core i5-13500H, Intel Iris Xe Graphics) running **macOS 26.7.3 (Tahoe, Build `25G342`)**.

> **Important / 使用前必读**：本仓库中的 `config.plist` 已对苹果三码（`MLB`、`ROM`、`SystemSerialNumber`、`SystemUUID`）做脱敏占位处理，使用前请务必用 [GenSMBIOS](https://github.com/corpnewt/GenSMBIOS) 为 `MacBookPro16,2` 重新生成并填入你自己的三码！

---

## 硬件配置 / Hardware Specs

| 组件 / Component | 型号 / Model |
| :--- | :--- |
| **机型 / Laptop** | Xiaomi Redmi Book 16 2024 (`TM2305`) |
| **处理器 / CPU** | Intel Core i5-13500H (13th Gen Raptor Lake-H, 4P + 8E, 12C / 16T) |
| **核显 / iGPU** | Intel Iris Xe Graphics (`8086:A7A0`, 80 EU, BIOS DVMT locked at 60 MB) |
| **屏幕 / Display** | 16" `2560 × 1600` eDP (60 Hz / 120 Hz panel — **use 60 Hz in macOS**) |
| **内存 / RAM** | 16 GB LPDDR5 |
| **无线网卡 / Wi-Fi & BT** | Intel AX211 (`8086:51F1` Wi-Fi + `8087:0033` Bluetooth on USB `HS07`) |
| **触摸板 / Touchpad** | Goodix `GXT7863` (`0x27C6:0x01E0`, I2C-HID on `I2C0 8086:51E8`, `GPI0 INTC1055`) |
| **声卡 / Audio** | Realtek ALC (`layout-id=13` via `DeviceProperties` + `AppleALC` + `SimpleHDA`) |
| **SMBIOS** | `MacBookPro16,2` (`Mac-5F9802EFE386AA28`, `CustomSMBIOSGuid=true` / `UpdateSMBIOSMode=Custom` 隔离 Windows 双系统) |
| **OpenCore / macOS** | OpenCore `1.0.8` · macOS `26.7.3` (Darwin `25.6.0`) |

---

## BIOS 设置 / BIOS Settings

| 选项 / Setting | 推荐值 / Value | 说明 / Notes |
| :--- | :--- | :--- |
| **Secure Boot** | `Disabled` | 必须关闭，否则无法引导 OpenCore |
| **Fast Boot** | `Disabled` | 建议关闭，避免 USB / 引导设备初始化不完整 |
| **VT-d / IOMMU** | 保持默认 | 当前 EFI 默认 `DisableIoMapper = true` 且禁用 `DMAR.aml` / `Drop DMAR Table`，无需在 BIOS 中改动 |
| **DVMT Pre-Allocated** | 锁死 `60 MB` | 本机 BIOS 物理锁死且无解锁项，已由 `-igfxdvmt` 与 `framebuffer-stolenmem=0000C003` 适配 |

---

## 功能状态 / Status

| 功能 / Feature | 状态 / Status | 说明 / Notes |
| :--- | :---: | :--- |
| **Intel Iris Xe 核显加速** | ✅ 正常 | 4 合 1 自定义构建 `WhateverXe 0.8.7`（[Mou7s/WhateverXe](https://github.com/Mou7s/WhateverXe)：[`feat/wex-noccs`](https://github.com/Mou7s/WhateverXe/tree/feat/wex-noccs) + [`fix/display13-wake-gate`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-wake-gate) + [`fix/display13-edp-warm-reboot`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-edp-warm-reboot) + [`fix/display13-hidpi-wm`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-hidpi-wm)，配套 `WhateverXe Graphics 0.4.6`）+ `AMFIAnchor 0.1.2` / `AMFIAnchorInjector`（`1536 MB`, Metal 2, 99.7% RC6, `-allow3d -disablegfxfirmware -igfxdvmt -wex-noccs`，修复 Electron/Skia Graphite Metal Compute RCS+CCS 卡死、支持 900p+ 2x Retina HiDPI 无异常引导，关联上游 [WhateverXe#200](https://github.com/b00t0x/WhateverXe/issues/200) / [#252](https://github.com/b00t0x/WhateverXe/issues/252) / [#297](https://github.com/b00t0x/WhateverXe/pull/297)） |
| **CPU 电源管理 & 大小核调度** | ✅ 正常 | 原生 XCPM (`SSDT-PLUG-ALT`) + `CpuTopologyRebuild 2.0.2` + `CpuTscSync`，待机封装 ~3.6 W，插电满血 4.7 GHz |
| **触摸板（原生 GPIO 中断）** | ✅ 正常 | 自定义修复版 `VoodooI2C` + `VoodooGPIO`（已提上游 [VoodooGPIO#23](https://github.com/VoodooI2C/VoodooGPIO/pull/23)）+ `VoodooI2CHID 476c90a`，静止 0 中断 |
| **Intel AX211 蓝牙** | ✅ 正常 | `IntelBluetoothFirmware 2.5.3` + `IntelBTPatcher 2.5.3` + `BlueToolFixup 2.7.2` (`Transport: USB`) |
| **Intel AX211 Wi-Fi** | ✅ 正常 | `itlwm 2.3.0` + [HeliPort](https://github.com/OpenIntelWireless/HeliPort/releases) |
| **声卡 / 扬声器 / 麦克风** | ✅ 正常 | `AppleALC 1.9.8` (`layout-id=13`) + `SimpleHDA 1.0.2` |
| **电池电量 / 背光 / 快捷键** | ✅ 正常 | `VirtualSMC` + `SMCBatteryManager` + `ECEnabler` + `BrightnessKeys` + 原生 `AppleBacklightDisplay`（`SSDT-PNLF` 位于 `Scope (\_SB)`、`_UID=19`，配合 `WhateverXeBacklightProfile` 注入 `F19T0c5d` 16-bit PWM 曲线） |
| **USB 定制** | ✅ 正常 | `USBToolBox` + `UTBMap`（含内建蓝牙 `HS07` = `255`） |
| **NVMe 功耗优化** | ✅ 正常 | `NVMeFix 1.1.3` |
| **图形化引导菜单** | ✅ 正常 | `OpenCanopy 1.0.8` + `Acidanthera\GoldenGate` 2x HiDPI 主题（按空格展开辅助项） |
| **macOS 热重启** | ✅ 正常 | `FACP 0xB2 → 0xCF9/0x0E` FULL_RST + `SetupVirtualMap=true` + `display13BootPanelPowerCycle`（macOS 内部重启可直接正常进桌面） |
| **息屏唤醒** | ✅ 正常 | `fix/display13-wake-gate` + `-wex-noccs`（已实测 39s 息屏唤醒正常恢复，无需禁用自动息屏） |
| **系统休眠** | ⚠️ 受限 | 13 代轻薄本仅支持 S0ix（Modern Standby），无传统 S3 深度睡眠，见下方避坑指南 |

---

## 安装后配置 / Post-Install

1. **Wi-Fi 客户端（HeliPort）**
   * 本 EFI 使用 `itlwm 2.3.0` 驱动 Intel AX211 无线网卡。进入 macOS 后请下载安装 [HeliPort](https://github.com/OpenIntelWireless/HeliPort/releases) 以扫描和连接 Wi-Fi，并建议在菜单中勾选开机自启。
   * 受限于 Intel 无线网卡与 `itlwm` 方案，不支持苹果原生隔空投送（AirDrop）、接力（Handoff）等连续互通功能。
2. **SIP 状态（`csr-active-config`）**
   * 当前 `NVRAM` 中 `csr-active-config` 设为 `03080000`（`0x803`），即部分关闭 SIP（允许加载未签名 AuxKC 驱动与系统卷补丁），为 `WhateverXe Graphics`（`/Library/Extensions` 与 `/Library/GPUBundles`）正常工作所需；`SimpleHDA 1.0.2` 采用纯内存动态链接（仅依赖 `DisableLinkeditJettison = true`），本身不依赖降低 SIP。
3. **`AMFIAnchor` 与 `AMFIAnchorInjector`（macOS 26 Tahoe 专用）**
   * 两者用于注入 `b00t0x` 代码签名信任锚点，使 `WhateverXe` 的用户态 Metal/GPU 组件在 macOS 26 下通过 AMFI 校验。
   * `config.plist` 中已为两者设置 `MaxKernel = 25.99.99`（仅在 macOS 26 / Darwin 25 生效），**未来跨大版本升级（如 macOS 27 / Darwin 26+）前请留意更新**，否则它们会自动停止加载并导致核显加速失效。

---

## 关键避坑指南 / Critical Caveats

1. **屏幕缩放（5 档 2x Retina HiDPI）与刷新率（`60 Hz`）**
   * 本机 BIOS 物理 DVMT 锁死在 **60 MB**，必须保留 `-igfxdvmt` 与 `framebuffer-stolenmem=0000C003`。
   * 自 `v1.2.0` 起，借助 `fix/display13-hidpi-wm`（整合上游 [WhateverXe#297](https://github.com/b00t0x/WhateverXe/pull/297) + 第 7 处 `Display13FBMemory::inspect` + `WM_LINETIME 0x45270` 未缩放基准点时钟修复），**即使在原厂 60 MB 锁死 DVMT 下，`1440 × 900`（`2880 × 1800`）及以上的 900p+ 2x Retina HiDPI 也能 0 报错稳定亮屏与引导**。
   * 仓库已附带 5 档 2x Retina HiDPI 覆盖文件 [`Extras/DisplayVendorID-9e5/DisplayProductID-c5d`](Extras/DisplayVendorID-9e5/DisplayProductID-c5d)（`1024 × 640`、`1280 × 800`、`1440 × 900`、`1600 × 1000`、`1680 × 1050`）。在仓库根目录执行以下一行命令即可安装并启用，重启后在 **系统设置 → 显示器** 中选择所需缩放档位：
     ```bash
     sudo mkdir -p /Library/Displays/Contents/Resources/Overrides/DisplayVendorID-9e5 && sudo cp Extras/DisplayVendorID-9e5/DisplayProductID-c5d /Library/Displays/Contents/Resources/Overrides/DisplayVendorID-9e5/ && sudo defaults write /Library/Preferences/com.apple.windowserver DisplayResolutionEnabled -bool true
     ```
   * **刷新率请仍保持 `60 Hz`**（`120 Hz` 尚未启用，切换 `120 Hz` 仍存在黑屏风险）。
2. **关机、重启与双系统切换**
   * **macOS 内部热重启已正常工作**：`config.plist` 已通过 `FACP 0xB2 → 0xCF9/0x0E` 强制冷复位补丁、`Booter → Quirks → SetupVirtualMap = true` 及自定义 `WhateverXe`（`display13BootPanelPowerCycle`）解决热重启黑屏问题，可直接在 macOS 中点击「重新启动」。
   * **Windows → macOS 跨系统切换仍建议冷启动（S5 断电）**：从 Windows 切回 macOS 时，仍建议关机断电 5~10 秒再开机，以彻底复位 Intel AX211 蓝牙固件状态。
3. **触摸板实体按压左键设置**
   * `VoodooInput 1.1.7` 模拟 Magic Trackpad 2 实体按压时固定上报 `Pressure = 120`。在 macOS 26 下，请前往 **系统设置 → 触控板 → 光标与点按**，将 **「点按」力度调为「轻」**（`Light`），即可 100% 稳定触发实体按压左键；同时也建议开启「轻点来点按」。
4. **填补 SMBIOS 三码**
   * 使用 [GenSMBIOS](https://github.com/corpnewt/GenSMBIOS) 生成 `MacBookPro16,2` 的三码，填入 `EFI/OC/config.plist` → `PlatformInfo` → `Generic` 下的 `MLB`、`ROM`、`SystemSerialNumber`、`SystemUUID`。
5. **`LauncherOption = Full`（主板 NVRAM 启动项）**
   * 当前 `Misc → Boot → LauncherOption` 设为 `Full`，适合安装在内置硬盘 EFI 分区做双系统时防止 Windows 抢占引导项；**若仅用 U 盘临时测试且不想向主板 NVRAM 写入 `OpenCore` 启动项，建议先改为 `Disabled`**。
6. **休眠态 `DMAR.aml`（切勿单独启用）**
   * `EFI/OC/ACPI/DMAR.aml` 与 `ACPI → Delete → Drop DMAR Table` 默认均处于禁用状态，且 `Kernel → Quirks → DisableIoMapper = true`。**切勿单独勾选 `DMAR.aml`**；如需尝试开启 VT-d，必须同步启用 `Drop DMAR Table`、启用 `DMAR.aml` 并关闭 `DisableIoMapper`，且需注意 `DMAR.aml` 中的 `DRHD#0`（`00:02.0` 核显）可能与 `WhateverXe` 存在兼容性风险。
7. **系统休眠与省电建议**
   * 自动息屏唤醒现已正常（无需再设置 `displaysleep 0`），但 13 代轻薄本普遍仅提供 S0ix（Modern Standby）而非传统 S3 深度睡眠。建议禁用系统休眠（保留自动息屏与锁屏），并在电池模式下开启低电量模式：
     ```bash
     sudo pmset -a disablesleep 1 hibernatemode 0 standby 0 powernap 0 proximitywake 0 tcpkeepalive 0 womp 0
     sudo pmset -b lowpowermode 1
     ```

---

## Credits & Upstream Contributions

* [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg), [Lilu](https://github.com/acidanthera/Lilu), [VirtualSMC](https://github.com/acidanthera/VirtualSMC), [AppleALC](https://github.com/acidanthera/AppleALC), [BrcmPatchRAM](https://github.com/acidanthera/BrcmPatchRAM), [NVMeFix](https://github.com/acidanthera/NVMeFix)
* [WhateverXe](https://github.com/b00t0x/WhateverXe), `AMFIAnchor` & `CpuTopologyRebuild` (`b00t0x`) — 4-in-1 custom build from [Mou7s/WhateverXe](https://github.com/Mou7s/WhateverXe) ([`feat/wex-noccs`](https://github.com/Mou7s/WhateverXe/tree/feat/wex-noccs), [`fix/display13-wake-gate`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-wake-gate), [`fix/display13-edp-warm-reboot`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-edp-warm-reboot), [`fix/display13-hidpi-wm`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-hidpi-wm)), addressing upstream [WhateverXe#200](https://github.com/b00t0x/WhateverXe/issues/200), [#252](https://github.com/b00t0x/WhateverXe/issues/252) & [#297](https://github.com/b00t0x/WhateverXe/pull/297) (credit: [coolchenK/WhateverXe](https://github.com/coolchenK/WhateverXe))
* `SimpleHDA` (`laobamac`) — macOS 26 (Tahoe) HDA audio restoration alongside `AppleALC`
* [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) & [VoodooGPIO](https://github.com/VoodooI2C/VoodooGPIO) — includes level-triggered interrupt storm fixes ([VoodooI2C#595](https://github.com/VoodooI2C/VoodooI2C/pull/595) & [VoodooGPIO#23](https://github.com/VoodooI2C/VoodooGPIO/pull/23)) + `VoodooI2CHID 476c90a` (#81 + #82)
* [lshbluesky/IntelBluetoothFirmware](https://github.com/lshbluesky/IntelBluetoothFirmware) (v2.5.3 Tahoe support) & [OpenIntelWireless/itlwm](https://github.com/OpenIntelWireless/itlwm) / [HeliPort](https://github.com/OpenIntelWireless/HeliPort)
