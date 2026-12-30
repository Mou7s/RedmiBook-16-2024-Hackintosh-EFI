# Xiaomi Redmi Book 16 2024 (`TM2305`) Hackintosh OpenCore EFI

**English** | [简体中文](README_ZH.md)

OpenCore `1.0.8` EFI for the **Xiaomi Redmi Book 16 2024** (`TM2305`, Intel 13th-gen Core i5-13500H, Intel Iris Xe Graphics) running **macOS 26.7.3 (Tahoe, Build `25G342`)**.

> **Important**: All SMBIOS identifiers (`MLB`, `ROM`, `SystemSerialNumber`, `SystemUUID`) in `EFI/OC/config.plist` have been sanitized with placeholders. Before booting, generate your own `MacBookPro16,2` SMBIOS values with [GenSMBIOS](https://github.com/corpnewt/GenSMBIOS) and fill them in!

---

## Hardware Specifications

| Component | Model / Details |
| :--- | :--- |
| **Laptop** | Xiaomi Redmi Book 16 2024 (`TM2305`) |
| **CPU** | Intel Core i5-13500H (13th Gen Raptor Lake-H, 4P + 8E, 12C / 16T) |
| **iGPU** | Intel Iris Xe Graphics (`8086:A7A0`, 80 EU, BIOS DVMT locked at 60 MB) |
| **Display** | 16" `2560 × 1600` eDP (Native **120 Hz + 10 bpc + 5-tier 2x Retina HiDPI** verified) |
| **RAM** | 16 GB LPDDR5 |
| **Wi-Fi & Bluetooth** | Intel AX211 (`8086:51F1` Wi-Fi + `8087:0033` Bluetooth on USB `HS07`) |
| **Touchpad** | Goodix `GXT7863` (`0x27C6:0x01E0`, I2C-HID on `I2C0 8086:51E8`, `GPI0 INTC1055`) |
| **Audio** | Realtek ALC (`layout-id=13` via `DeviceProperties` + `AppleALC` + `SimpleHDA`) |
| **SMBIOS** | `MacBookPro16,2` (`Mac-5F9802EFE386AA28`, `CustomSMBIOSGuid=true` / `UpdateSMBIOSMode=Custom` for Windows dual-boot isolation) |
| **OpenCore / macOS** | OpenCore `1.0.8` · macOS `26.7.3` (Darwin `25.6.0`) |

---

## BIOS Settings

| Setting | Recommended Value | Notes |
| :--- | :--- | :--- |
| **Secure Boot** | `Disabled` | Required to boot OpenCore |
| **Fast Boot** | `Disabled` | Recommended to avoid incomplete USB and boot-device initialization |
| **VT-d / IOMMU** | Keep default | `DisableIoMapper = true` is enabled and `DMAR.aml` / `Drop DMAR Table` are disabled by default; no BIOS changes needed |
| **DVMT Pre-Allocated** | Locked at `60 MB` | Hard-locked in stock BIOS with no unlock option; fully handled by `-igfxdvmt`, `framebuffer-stolenmem=0000C003`, and the 5-in-1 `WhateverXe` build |

---

## Feature Status

| Feature | Status | Notes |
| :--- | :---: | :--- |
| **Intel Iris Xe Graphics Acceleration** | ✅ Working | Custom `WhateverXe 0.8.7` ([Mou7s/WhateverXe](https://github.com/Mou7s/WhateverXe): `local/redmibook-combined` — `feat/wex-noccs` + `fix/display13-wake-gate` + `fix/display13-edp-warm-reboot` + `fix/display13-hidpi-wm` + `fix/display13-scaler-cdclk` + WebKit Metal `CS` allowlist + RCS0 recovery/throttling/`FF_MODE2` fix + `Wa_14010919138` + `CSB12-intake` same-context guard, paired with `WhateverXe Graphics 0.4.6`) + `AMFIAnchor 0.1.2` / `AMFIAnchorInjector` (`1536 MB`, Metal 2, 99.7% RC6, boot-args `-allow3d -disablegfxfirmware -igfxdvmt -wex-noccs -wex-rcs-wa lilucpu=17`; fixes Safari WebKit Metal acceleration, `Signature 803` RCS0 `ConstCacheInv` hangs, post-`GPURestart` lag, `CSB12-intake` panics, and Electron/Skia Graphite hangs; references upstream [WhateverXe#200](https://github.com/b00t0x/WhateverXe/issues/200) / [#252](https://github.com/b00t0x/WhateverXe/issues/252) / [#297](https://github.com/b00t0x/WhateverXe/issues/297) / [#304](https://github.com/b00t0x/WhateverXe/issues/304)) |
| **Native 120 Hz / 10 bpc / HiDPI** | ✅ Working | Paired with [`Extras/DisplayVendorID-9e5/DisplayProductID-c5d`](Extras/DisplayVendorID-9e5/DisplayProductID-c5d) and `fix/display13-scaler-cdclk`: native **`2560 × 1600 @ 120 Hz` + 10 bpc + 5-tier 2x Retina HiDPI**, verified with zero-flicker reboots at `1440 × 900 @ 120 Hz` on the 60 MB locked DVMT |
| **CPU Power Management, Scheduling & Sensors** | ✅ Working | Native XCPM (`SSDT-PLUG-ALT`) + `HybridPM.kext` (`hpmpl1=47`: fixes 13th-gen P-core 78.7 MHz HWP scaling, sets `EPP=64`, disables Energy-Efficient Turbo `MSR 0x1FC[19]`, enables autonomous HWP `hwpauto` & C8/C10, and unlocks `MSR 0x610` + `MCHBAR 0x59A0` PL1/PL2) + **`PMProbe.kext` v1.1.0** (auto-unlocks `MSR 0x65C` `PSys` platform power limit on boot from `45W/56.25W` to **`90W/100W`**, with live `debug.pmprobe.*` register readback) + `SSDT-PERF.aml` (auto-switches `H_EC.STNM=4` / 47W on AC and `STNM=2` Silent / 20W on battery) + `CpuTopologyRebuild 2.0.2` + `CpuTscSync` + `SMCProcessor 1.3.8` (`lilucpu=17`). 16-process load reaches **55.65 W burst / 45.2–48.2 W sustained** (`CPU LIMIT THERMAL` only) |
| **Touchpad (Native GPIO Interrupts)** | ✅ Working | Custom-patched `VoodooI2C` + `VoodooGPIO` (upstreamed in [VoodooGPIO#23](https://github.com/VoodooI2C/VoodooGPIO/pull/23)) + `VoodooI2CHID 476c90a`, 0 interrupts at idle |
| **Intel AX211 Bluetooth** | ✅ Working | `IntelBluetoothFirmware 2.5.3` + `IntelBTPatcher 2.5.3` + `BlueToolFixup 2.7.2` (`Transport: USB`) |
| **Intel AX211 Wi-Fi** | ✅ Working | `itlwm 2.3.0` + [HeliPort](https://github.com/OpenIntelWireless/HeliPort/releases) |
| **Audio / Speakers / Microphone** | ✅ Working | `AppleALC 1.9.8` (`layout-id=13`) + `SimpleHDA 1.0.2` |
| **Battery / Backlight / Hotkeys** | ✅ Working | `VirtualSMC` + `SMCBatteryManager` + `ECEnabler` + `SSDT-BATC` (`BAT0._BIX → XBIX`, reads real EC `BTCC` register on macOS with `0xFFFF → 0` fallback, fixing `CycleCount = 65535` false "Service Recommended" warning) + `BrightnessKeys` + native `AppleBacklightDisplay` (`SSDT-PNLF` in `Scope (\_SB)`, `_UID=19`, injecting the `F19T0c5d` 16-bit PWM curve via `WhateverXeBacklightProfile`) |
| **USB Mapping** | ✅ Working | `USBToolBox` + `UTBMap` (internal Bluetooth `HS07` set to type `255`) |
| **NVMe Power Management** | ✅ Working | `NVMeFix 1.1.3` |
| **Graphical Boot Picker** | ✅ Working | `OpenCanopy 1.0.8` + `Acidanthera\GoldenGate` 2x HiDPI theme (press Space to reveal auxiliary entries) |
| **macOS Warm Reboot** | ✅ Working | `FACP 0xB2 → 0xCF9/0x0E` FULL_RST + `SetupVirtualMap=true` + `display13BootPanelPowerCycle` (reboots cleanly back to the desktop from inside macOS) |
| **Display Sleep & Wake** | ⚠️ Intermittent | The panel can stay dark after locking. See section 5 for a workaround. |
| **System Sleep (S0ix)** | ⚠️ Limited | 13th-gen ultrabooks only expose S0ix (Modern Standby) without legacy S3 deep sleep; disable system sleep and display sleep via the `pmset` snippet below |

---

## Quick Start & Post-Install

### 1. Generate SMBIOS Identifiers

Run [GenSMBIOS](https://github.com/corpnewt/GenSMBIOS) to generate identifiers for **`MacBookPro16,2`**, then populate `MLB`, `ROM`, `SystemSerialNumber`, and `SystemUUID` under `PlatformInfo` → `Generic` in `EFI/OC/config.plist`.

### 2. Enable Native 120 Hz + 10 bpc + 5-Tier 2x Retina HiDPI

Because the stock BIOS locks DVMT at **60 MB**, keep `-igfxdvmt` and `framebuffer-stolenmem=0000C003` intact. With `fix/display13-hidpi-wm` and `fix/display13-scaler-cdclk` in `WhateverXe 0.8.7`, native **`2560 × 1600 @ 120 Hz`**, **10 bpc color**, and 5-tier 2x Retina HiDPI (`1024 × 640`, `1280 × 800`, `1440 × 900`, `1600 × 1000`, `1680 × 1050`) work cleanly—verified with zero-flicker reboots at `1440 × 900 @ 120 Hz`.

Run this single command from the repository root to install [`Extras/DisplayVendorID-9e5/DisplayProductID-c5d`](Extras/DisplayVendorID-9e5/DisplayProductID-c5d) and enable HiDPI, then reboot and pick your refresh rate (`120 Hz`) and scaling tier in **System Settings → Displays**:

```bash
sudo mkdir -p /Library/Displays/Contents/Resources/Overrides/DisplayVendorID-9e5 && sudo cp Extras/DisplayVendorID-9e5/DisplayProductID-c5d /Library/Displays/Contents/Resources/Overrides/DisplayVendorID-9e5/ && sudo defaults write /Library/Preferences/com.apple.windowserver DisplayResolutionEnabled -bool true
```

### 3. Install the Wi-Fi Client (HeliPort)

This EFI drives the Intel AX211 Wi-Fi adapter with `itlwm 2.3.0`. After booting into macOS, install [HeliPort](https://github.com/OpenIntelWireless/HeliPort/releases) to connect to Wi-Fi and enable launch at login.

> Due to Intel Wi-Fi / `itlwm` limitations, Apple Continuity features such as AirDrop and Handoff are not supported.

### 4. Configure Physical Touchpad Click

`VoodooInput 1.1.7` emulates a Magic Trackpad 2 physical click with a fixed `Pressure = 120`. On macOS 26, open **System Settings → Trackpad → Point & Click** and set **Click** firmness to **Light** for 100% reliable physical left-clicks; enabling **Tap to click** is also recommended.

### 5. Power & Sleep Configuration (S0ix)

This laptop supports S0ix and lacks traditional S3 sleep. To reduce the risk of a black screen, disable system and idle display sleep. The macOS lock screen can still turn the display off after 30 seconds with `displaysleep 0`.

```bash
sudo pmset -a disablesleep 1 sleep 0 hibernatemode 0 standby 0 powernap 0 proximitywake 0 tcpkeepalive 0 womp 0
sudo pmset -b displaysleep 0 lowpowermode 1
sudo pmset -c displaysleep 0
```


To guard against the lock screen timer, run `bash tools/lock-display-guard/manage.sh install` from the repository root with Xcode Command Line Tools installed. The agent starts at user login, requests that the display stay on while locked, and releases the request on unlock. This increases battery use while locked. Driver wake failures and lid or manual display sleep remain unresolved. Run `bash tools/lock-display-guard/manage.sh uninstall` to remove the agent without changing `pmset` settings.
### 6. Prevent Progressive UI Lag After ~1 Hour (`mediaanalysisd`)

If the UI becomes progressively laggy after ~1 hour of use (and toggling the display resolution temporarily clears it), the culprit is macOS background media/photo analysis (`mediaanalysisd` / `photoanalysisd`) triggering recurring Metal/IGC shader compilation failures under `WhateverXe`. This eventually causes a `WAIT_ON_SCANLINE` `GPURestart` that resets the GPU ring without re-arming `IOAccelDisplayPipe`, leaving the display pipe degraded until a modeset/resolution switch. **`1440 × 900 @ 120 Hz` itself does not need to be lowered.**

Disable both user LaunchAgents (fully reversible, no SIP or root-FS changes required):

```bash
launchctl bootout gui/$(id -u) /System/Library/LaunchAgents/com.apple.mediaanalysisd.plist 2>/dev/null; launchctl disable gui/$(id -u)/com.apple.mediaanalysisd
launchctl bootout gui/$(id -u) /System/Library/LaunchAgents/com.apple.photoanalysisd.plist 2>/dev/null; launchctl disable gui/$(id -u)/com.apple.photoanalysisd
```

To restore them later:

```bash
launchctl enable gui/$(id -u)/com.apple.mediaanalysisd && launchctl bootstrap gui/$(id -u) /System/Library/LaunchAgents/com.apple.mediaanalysisd.plist
launchctl enable gui/$(id -u)/com.apple.photoanalysisd && launchctl bootstrap gui/$(id -u) /System/Library/LaunchAgents/com.apple.photoanalysisd.plist
```

### 7. Unlock Native 120 Hz Animations in Safari

With the updated `WhateverXe 0.8.7` build, `com.apple.WebKit.GPU` now loads `AppleIntelTGLGraphicsMTLDriver` and `@loader_path/CS` cleanly (full Metal acceleration for Canvas, WebGL, WebGPU, and CSS compositing). By default, Safari still caps page animations at 60 fps on 120 Hz panels—open **Safari → Settings → Feature Flags**, uncheck **Prefer Page Rendering Updates near 60fps**, and restart Safari to unlock native 120 Hz scrolling and animations.

---

## Important Notes & Caveats

1. **SIP Configuration (`csr-active-config = 0x803`)**
   * `NVRAM` sets `csr-active-config` to `03080000` (`0x803`) to partially disable SIP (allowing unsigned AuxKC extensions and system volume patches), which is required by `WhateverXe Graphics` (`/Library/Extensions` and `/Library/GPUBundles`).
   * `SimpleHDA 1.0.2` uses in-memory dynamic linking (relying only on `DisableLinkeditJettison = true`) and does not itself require lowered SIP.
2. **`AMFIAnchor` & `AMFIAnchorInjector` (`MaxKernel` Guard)**
   * Both kexts inject the `b00t0x` code-signing trust anchor so `WhateverXe`'s userspace Metal/GPU bundles pass AMFI verification on macOS 26.
   * Both entries set `MaxKernel = 25.99.99` in `config.plist` (active on macOS 26 / Darwin 25 only). **Check for updated versions before upgrading to a newer major macOS release (e.g., macOS 27 / Darwin 26+)**, otherwise they will stop loading and GPU acceleration will fail.
3. **`LauncherOption = Full` (Firmware NVRAM Boot Entry)**
   * `Misc → Boot → LauncherOption` is set to `Full` to keep Windows from overwriting the OpenCore boot entry on an internal dual-boot drive.
   * **If you are only testing from a USB flash drive and do not want an `OpenCore` entry written to motherboard NVRAM, change it to `Disabled` first.**
4. **Dormant `DMAR.aml` (Do Not Enable Alone)**
   * `EFI/OC/ACPI/DMAR.aml` and `ACPI → Delete → Drop DMAR Table` are both disabled by default, with `Kernel → Quirks → DisableIoMapper = true`.
   * **Never enable `DMAR.aml` by itself.** If you experiment with VT-d, you must simultaneously enable `Drop DMAR Table`, enable `DMAR.aml`, and set `DisableIoMapper = false`—noting that `DRHD#0` (`00:02.0` iGPU) in `DMAR.aml` may conflict with `WhateverXe`.
5. **Shutdown, Reboot & Dual-Boot Switching**
   * **Warm reboots within macOS work natively** via the Apple menu's Restart option.
   * **Cold boot (S5 power-off) is still recommended when switching from Windows to macOS**: power off for 5–10 seconds so the Intel AX211 Bluetooth firmware fully resets.
6. **Full-Speed Power Delivery & `Fn + K` Limitation**
   * **A 100 W (20V 5A) USB-C PD adapter with a 5A E-Marker cable is required for full 45–55 W sustained performance** (direct connection, not power-shared on a multi-port charger or dock). On **≤65 W** adapters (e.g., 45 W / 65 W), even with `MSR 0x610`, `MCHBAR 0x59A0`, and `MSR 0x65C` unlocked, the EC firmware enforces hardware throttling via `MSR 0x64F` `OTHER` (`CPU/GPU LIMIT ICCMAX/PL4/OTHER` in `powermetrics`, and `active=[OTHER]` even at idle in `sysctl debug.pmprobe.msr_64f`), capping CPU package power at **~20–22 W**. This is hardware EC protection rather than a `HybridPM` / `PMProbe` regression; switching back to a 100 W adapter clears it automatically.
   * **`Fn + K` performance mode switching does not work on macOS** (it relies on Xiaomi's Windows WMI driver). AC/battery and wake profile switching is handled automatically by `SSDT-PERF.aml` (hooking `H_EC._REG`, `H_EC._Q0A`, and `_WAK` to write `H_EC.STNM`).

---

## Changelog

### v1.3.4
* **Unlocked `MSR 0x65C` (`PSys`) Platform Power Limit (`PMProbe.kext` v1.1.0)**: Root-caused the drop back to `24.9–26.8 W` (`CPU LIMIT PL1`) — `MSR 0x610` and `MCHBAR 0x59A0` were never overwritten; the real cap was the untouched **`MSR 0x65C` (`PSys` platform power limit)** at **`PL1 = 45 W / PL2 = 56.25 W`** (leaving only ~25 W / ~34 W for the CPU package after system/VRM overhead). Added pure-`IOService` `EFI/OC/Kexts/PMProbe.kext` (source in `tools/pm-probe/`), which auto-unlocks `MSR 0x65C` to **`PL1 = 90 W / PL2 = 100 W`** on boot (matches the 100 W 20V 5A adapter; configurable via `pmppsys=<W>` / `-pmpnoauto`) and exposes live uncached `debug.pmprobe.*` MSR/MCHBAR sysctls.
* **Verified Load Results**: 16-process load progressed from `24.9–26.8 W` (`CPU LIMIT PL1`) → `33.4–34.7 W` with `PSys PL1=100W` only (`CPU LIMIT PL2_PL3`) → **`55.65 W` burst / `45.2–48.2 W` sustained** with both `PL1=90W` and `PL2=100W` (`CPU LIMIT THERMAL` only; zero `PL1`/`PL2_PL3` throttling).
* **USB Idle & Local Tooling**: Switched `boot-args` to `hpmcamidle=5000 hpmbtidle=10000` (removed `-hpmusboff`), updated `UTBMap.kext`, and added `tools/lid-pseudo-sleep/`.

### v1.3.3
* **13th-Gen Hybrid CPU Performance Unlock (`HybridPM.kext` + `hpmpl1=47 -hpmusboff`)**: Added a custom-built `HybridPM.kext` (based on `Thatisjigen/HybridPM` / `JulioNectar` XE-PM, extended with `MSR 0x610` + `MCHBAR 0x59A0` PL1/PL2 unlock and live `debug.hybridpm.pl1_w` / `msr_pl1_*` sysctls) to fix the Apple XCPM 100 MHz vs. 78.7 MHz P-core HWP scaling mismatch, set `EPP = 64`, disable Energy-Efficient Turbo (`MSR 0x1FC[19]`), enable autonomous HWP + C8/C10, and pass `-hpmusboff` to leave Bluetooth/camera USB untouched. Verified under 16-thread AVX2/FMA load on AC: boosted from `26.5 W / 2.40 GHz` to **`39 W / 3.44 GHz`** (settling at **`29–30 W / 3.05 GHz`** sustained after 10s due to EC PECI hardware limits without Windows Intel DPTF — a +27% to +43% all-core clock gain).
* **Automatic AC Performance / Battery Silent Switching (`SSDT-PERF.aml`)**: Added `EFI/OC/ACPI/SSDT-PERF.aml` with 3 `DSDT`-scoped renames (`H_EC._REG → XREG`, `H_EC._Q0A → XQ0A`, `_WAK → XWAK`). Guarded by `_OSI("Darwin")` (Windows dual-boot untouched), automatically writes `H_EC.STNM = 4` (Geek/Full-Speed) + `PPL1 = 47W` on AC and `STNM = 2` (Silent) + `PPL1 = 20W` on battery.

### v1.3.2
* **Safari WebKit Metal Hardware Acceleration (`WhateverXe 0.8.7`)**: Added `"CS"` to the `Client::WebKitGPU` `AppleIntelTGLGraphicsMTLDriver.bundle` sandbox allowlist (`kern_xe_data_policy.hpp`), fixing `com.apple.WebKit.GPU` failing to `dlopen` `AppleIntelTGLGraphicsMTLDriver` (`@loader_path/CS` blocked by sandbox) and restoring native Metal GPU acceleration in Safari.
* **Post-`GPURestart` UI Lag Fix (`WhateverXe 0.8.7`)**: Extended bounded single-pass stamp completion in `kern_tgl_recovery.hpp` to `RCS0` (`engine == 0`) with `affected+0x17C` clear, re-applied `FF_MODE2` (`0x6604 = 0xE0040000`) after `GDRST`, and zeroed `IGHwCsStatsTracker::LastContextRunTimeNS[0..3]` in `wrapTGLCSBReset` so multi-second GPU hangs cannot leave `IGScheduler5::verifyThrottling` throttling the UI.
* **`CSB12-intake error=4` Kernel Panic Fix (`WhateverXe 0.8.7`)**: Added live bank-state-aware handling in `wrapTGLCSBProcess` for the rare Gen12 same-context `!newQueue && detail == 0` CSB transition (`r82` / `r113 CSB12-intake` panic) instead of unconditionally panicking, with live `TGLCSB12SameCtxLive` telemetry.
* **`Signature 803` Hardware WA & Hang Telemetry (`WhateverXe 0.8.7`)**: Enabled native `Wa_14010919138` (`GEN7_FF_THREAD_MODE` `0x20A0[19]`, preserved across resets via `_rcsResetRegisters[10]`), enabled `TGLSubmitHistoryReady` on A7A0, fixed `kern_tgl_hang_detail.hpp` ring BBS matching (`0x18800101`/`0x18900101`) and forward stamp scan to `tail`, and added an opt-in `-wex-rcs-wa=<mask>` debug flag (default `0`).

### v1.3.1
* **Battery Cycle Count (`SSDT-BATC.aml`)**: Added `EFI/OC/ACPI/SSDT-BATC.aml` with an `ACPI → Patch` rename (`BAT0._BIX → XBIX`) to read the real Embedded Controller `BTCC` register on macOS (with an `0xFFFF → 0` fallback), fixing the bogus `CycleCount = 65535` reading and false "Service Recommended" battery health warning.
* **CPU Sensors (`lilucpu=17`)**: Added `lilucpu=17` to `boot-args` so `SMCProcessor 1.3.8` recognizes the i5-13500H (`0xBA` Raptor Lake-H) CPUID and exposes CPU temperature, power, and voltage sensors.

---

## Credits & Upstream Contributions

* [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg), [Lilu](https://github.com/acidanthera/Lilu), [VirtualSMC](https://github.com/acidanthera/VirtualSMC), [AppleALC](https://github.com/acidanthera/AppleALC), [BrcmPatchRAM](https://github.com/acidanthera/BrcmPatchRAM), [NVMeFix](https://github.com/acidanthera/NVMeFix)
* [WhateverXe](https://github.com/b00t0x/WhateverXe), `AMFIAnchor`, and `CpuTopologyRebuild` (`b00t0x`) — 5-in-1 custom build from [Mou7s/WhateverXe](https://github.com/Mou7s/WhateverXe) ([`feat/wex-noccs`](https://github.com/Mou7s/WhateverXe/tree/feat/wex-noccs), [`fix/display13-wake-gate`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-wake-gate), [`fix/display13-edp-warm-reboot`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-edp-warm-reboot), [`fix/display13-hidpi-wm`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-hidpi-wm), [`fix/display13-scaler-cdclk`](https://github.com/Mou7s/WhateverXe/tree/fix/display13-scaler-cdclk)), addressing upstream [WhateverXe#200](https://github.com/b00t0x/WhateverXe/issues/200), [#252](https://github.com/b00t0x/WhateverXe/issues/252), [#297](https://github.com/b00t0x/WhateverXe/issues/297) (credit: [coolchenK/WhateverXe](https://github.com/coolchenK/WhateverXe)), and [#304](https://github.com/b00t0x/WhateverXe/issues/304)
* `SimpleHDA` (`laobamac`) — macOS 26 (Tahoe) HDA audio restoration alongside `AppleALC`
* [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) & [VoodooGPIO](https://github.com/VoodooI2C/VoodooGPIO) — includes level-triggered interrupt storm fixes ([VoodooI2C#595](https://github.com/VoodooI2C/VoodooI2C/pull/595) & [VoodooGPIO#23](https://github.com/VoodooI2C/VoodooGPIO/pull/23)) + `VoodooI2CHID 476c90a` (#81 + #82)
* [lshbluesky/IntelBluetoothFirmware](https://github.com/lshbluesky/IntelBluetoothFirmware) (v2.5.3 Tahoe support) & [OpenIntelWireless/itlwm](https://github.com/OpenIntelWireless/itlwm) / [HeliPort](https://github.com/OpenIntelWireless/HeliPort)
* [Thatisjigen/HybridPM](https://github.com/Thatisjigen/HybridPM) & [JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe) (XE-PM / `HybridPM.kext`, non-profit distribution with attribution under TSNPL-1.0)
