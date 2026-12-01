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
| **声卡 / Audio** | Realtek ALC (`alcid=13` via `AppleALC` + `SimpleHDA`) |
| **SMBIOS** | `MacBookPro16,2` (`Mac-5F9802EFE386AA28`) |
| **OpenCore / macOS** | OpenCore `1.0.8` · macOS `26.7.3` (Darwin `25.6.0`) |

---

## 功能状态 / Status

| 功能 / Feature | 状态 / Status | 说明 / Notes |
| :--- | :---: | :--- |
| **Intel Iris Xe 核显加速** | ✅ 正常 | `WhateverXe 0.8.6` (`1536 MB`, Metal 2, 99.7% RC6, `-allow3d -disablegfxfirmware -igfxdvmt`) |
| **CPU 电源管理 & 大小核调度** | ✅ 正常 | 原生 XCPM (`SSDT-PLUG-ALT`) + `CpuTopologyRebuild 2.0.2` + `CpuTscSync`，待机封装 ~3.6 W，插电满血 4.7 GHz |
| **触摸板（原生 GPIO 中断）** | ✅ 正常 | 自定义修复版 `VoodooI2C` + `VoodooGPIO`（已提上游 [VoodooGPIO#23](https://github.com/VoodooI2C/VoodooGPIO/pull/23)）+ `VoodooI2CHID 476c90a`，静止 0 中断 |
| **Intel AX211 蓝牙** | ✅ 正常 | `IntelBluetoothFirmware 2.5.3` + `IntelBTPatcher 2.5.3` + `BlueToolFixup 2.7.2` (`Transport: USB`) |
| **Intel AX211 Wi-Fi** | ✅ 正常 | `itlwm 2.3.0` + HeliPort |
| **声卡 / 扬声器 / 麦克风** | ✅ 正常 | `AppleALC 1.9.8` (`alcid=13`) + `SimpleHDA` |
| **电池电量 / 背光 / 快捷键** | ✅ 正常 | `VirtualSMC` + `SMCBatteryManager` + `ECEnabler` + `SSDT-PNLF` + `BrightnessKeys` |
| **USB 定制** | ✅ 正常 | `USBToolBox` + `UTBMap`（含内建蓝牙 `HS07` = `255`） |
| **NVMe 功耗优化** | ✅ 正常 | `NVMeFix 1.1.3` |
| **图形化引导菜单** | ✅ 正常 | `OpenCanopy 1.0.8` + `Acidanthera\GoldenGate` 2x HiDPI 主题（按空格展开辅助项） |
| **睡眠唤醒 / 热重启** | ⚠️ 受限 | `WhateverXe 0.8.6` 存在显示管线唤醒/热复位黑屏限制，见下方避坑指南 |

---

## 关键避坑指南 / Critical Caveats

1. **屏幕缩放与刷新率（防黑屏铁律）**
   * 本机 BIOS 物理 DVMT 锁死在 **60 MB**，必须保留 `-igfxdvmt` 与 `framebuffer-stolenmem=0000C003`。
   * **请锁定分辨率缩放为 `1280 × 800`（默认整数 2x HiDPI，`2560 × 1600`）或原生 `2560 × 1600`，且保持 `60 Hz`**。
   * **切勿选择 `1680 × 1050`（`3360 × 2100` 非整数超采样）或 `120 Hz`**，否则会触发 Display13 DBUF 水位溢出导致黑屏。
2. **关机、重启与双系统切换**
   * 受当前 `WhateverXe 0.8.6` 与本机 eDP 面板热复位限制，**请使用「关机 → 再开机」（冷启动 S5 断电）代替热重启**（无论是 macOS 内部重启还是从 Windows 切回 macOS，建议断电 5~10 秒再开机以复位 eDP 面板和 Intel AX211 蓝牙固件）。
3. **触摸板实体按压左键设置**
   * `VoodooInput 1.1.7` 模拟 Magic Trackpad 2 实体按压时固定上报 `Pressure = 120`。在 macOS 26 下，请前往 **系统设置 → 触控板 → 光标与点按**，将 **「点按」力度调为「轻」**（`Light`），即可 100% 稳定触发实体按压左键；同时也建议开启「轻点来点按」。
4. **填补 SMBIOS 三码**
   * 使用 [GenSMBIOS](https://github.com/corpnewt/GenSMBIOS) 生成 `MacBookPro16,2` 的三码，填入 `EFI/OC/config.plist` → `PlatformInfo` → `Generic` 下的 `MLB`、`ROM`、`SystemSerialNumber`、`SystemUUID`。
5. **休眠与省电建议**
   * `WhateverXe 0.8.6` 目前在系统睡眠唤醒（`AppleIntelFramebuffer SetState 0 -> 1`）时可能触发黑屏/中断风暴重启，建议禁用系统睡眠并用锁屏/屏保代替，同时在电池模式下开启低电量模式：
     ```bash
     sudo pmset -a disablesleep 1 hibernatemode 0 standby 0 powernap 0 proximitywake 0 tcpkeepalive 0 womp 0
     sudo pmset -b lowpowermode 1
     ```

---

## Credits & Upstream Contributions

* [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg), [Lilu](https://github.com/acidanthera/Lilu), [VirtualSMC](https://github.com/acidanthera/VirtualSMC), [AppleALC](https://github.com/acidanthera/AppleALC), [BrcmPatchRAM](https://github.com/acidanthera/BrcmPatchRAM), [NVMeFix](https://github.com/acidanthera/NVMeFix)
* [WhateverXe](https://github.com/b00t0x/WhateverXe) & `CpuTopologyRebuild` (`b00t0x`)
* [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) & [VoodooGPIO](https://github.com/VoodooI2C/VoodooGPIO) — includes level-triggered interrupt storm fixes ([VoodooI2C#595](https://github.com/VoodooI2C/VoodooI2C/pull/595) & [VoodooGPIO#23](https://github.com/VoodooI2C/VoodooGPIO/pull/23)) + `VoodooI2CHID 476c90a` (#81 + #82)
* [lshbluesky/IntelBluetoothFirmware](https://github.com/lshbluesky/IntelBluetoothFirmware) (v2.5.3 Tahoe support) & [OpenIntelWireless/itlwm](https://github.com/OpenIntelWireless/itlwm)
