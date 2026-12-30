# PMProbe.kext

Minimal pure-`IOService` diagnostic and safe tuning kext (`org.redmibook.PMProbe` v1.1.0) for OpenCore injection on macOS 11–26 (`x86_64`). No Lilu dependency.

On boot, `PMProbe.kext` automatically unlocks `MSR 0x65C` (`MSR_PLATFORM_POWER_LIMIT` / PSys) from the stock `45W / 56.25W` to **`PL1 = 90W / PL2 = 100W`** (matches the 100 W 20V 5A adapter, clears Clamp bits, preserves time windows, respects lock bit `63`).

## Boot Arguments

- `pmppsys=<W>` — set both `MSR 0x65C` PSys PL1 and PL2 to `<W>` (`5..120`) on boot.
- `-pmpnoauto` — disable automatic boot-time `MSR 0x65C` unlocking (read-only probe mode).

## Build

```sh
cd tools/pm-probe
make
```

Output: `tools/pm-probe/build/PMProbe.kext`.

## Sysctls (`debug.pmprobe.*`)

All read-only sysctls query live hardware on every read (no caching):

| Sysctl | Type | Description |
| --- | --- | --- |
| `debug.pmprobe.unit_w_div` | `int` | RAPL power unit divisor from `MSR 0x606[3:0]` (typically `8` for 1/8 W) |
| `debug.pmprobe.msr_610` | `string` | `MSR_PKG_POWER_LIMIT` (`0x610`): hex `lo:hi` + decoded PL1/PL2 W, En/Cl/Lock |
| `debug.pmprobe.msr_65c` | `string` | `MSR_PLATFORM_POWER_LIMIT` (`0x65C` / PSys): hex `lo:hi` + decoded PL1/PL2 W, En/Cl/Lock |
| `debug.pmprobe.msr_601` | `string` | `VR_CURRENT_CONFIG` (`0x601` / PL4): hex `lo:hi` |
| `debug.pmprobe.msr_64f` | `string` | `IA32_PERF_LIMIT_REASONS` (`0x64F`): hex `lo:hi` + decoded active `[15:0]` & log `[31:16]` bits |
| `debug.pmprobe.msr_1fc` | `string` | `MSR_POWER_CTL` (`0x1FC`): hex `lo:hi` + `bdprochot` (bit 0) + `eet_off` (bit 19) |
| `debug.pmprobe.msr_1a2` | `string` | `MSR_TEMPERATURE_TARGET` (`0x1A2`): hex `lo:hi` + `tjmax` + `tcc_offset` |
| `debug.pmprobe.mchbar_phys` | `string` | Physical `MCHBAR` from PCI `0:0.0` config `0x48:0x4C` (`& 0x7ffffe0000`) + enable bit |
| `debug.pmprobe.mchbar_59a0` | `string` | Live 32-bit MMIO read of `MCHBAR+0x59A0` (PL1 W/En/Cl) |
| `debug.pmprobe.mchbar_59a4` | `string` | Live 32-bit MMIO read of `MCHBAR+0x59A4` (PL2 W/En/Cl/Lock) |

### Root-only writable sysctls

| Sysctl | Type | Behavior |
| --- | --- | --- |
| `debug.pmprobe.psys_pl1_w` | `int` | Read: decoded `MSR 0x65C` PL1 W (`-1` if unreadable/locked). Write `5..120`: updates PL1 `[14:0]`, sets Enable bit `15`, clears Clamp bit `16`, preserves PL2 & time windows; returns `EPERM` if lock bit `63` is set. |
| `debug.pmprobe.psys_pl2_w` | `int` | Read: decoded `MSR 0x65C` PL2 W (`-1` if unreadable/locked). Write `5..120`: updates PL2 `[46:32]`, sets Enable bit `47`, clears Clamp bit `48`, preserves PL1 & time windows; returns `EPERM` if lock bit `63` is set. |
| `debug.pmprobe.clear_bdprochot` | `int` | Read: `MSR 0x1FC & 1`. Write `1`: clears bit `0` (`BD PROCHOT`), preserves all other bits (including `EE Turbo` bit `19`). |
| `debug.pmprobe.clear_64f_log` | `int` | Read: `(MSR 0x64F >> 16) & 0xFFFF`. Write `1`: clears sticky log bits `[31:16]` (RW0C) while preserving active bits `[15:0]`. |

## Safety Notes

- MSR reads use `rdmsr_carefully()` so unsupported MSRs return `unreadable (GP)` / `EIO` instead of causing a `#GP` kernel panic.
- MSR writes probe readability via `rdmsr_carefully()` before `wrmsr64()`, check lock bits where applicable, and verify by read-back.
- MCHBAR MMIO reads check the PCI `0:0.0` enable bit and non-zero base, map only the 4 KB page at `mchbar | 0x5000` with `kIOMapInhibitCache`, and unmap/release immediately after each read.

## Troubleshooting Notes

- **Stuck at ~20–22 W with `active=[OTHER]` in `debug.pmprobe.msr_64f` (even at idle)**: If `msr_610` (`47W/64W`), `mchbar_59a0/59a4` (`47W/64W`), and `msr_65c` (`90W/100W`) are all unlocked but `powermetrics` reports `CPU/GPU LIMIT ICCMAX/PL4/OTHER` and `debug.pmprobe.msr_64f` keeps `active=[OTHER]` asserted, the EC is enforcing low-wattage adapter protection (typically caused by using a ≤65 W / power-shared USB-C PD charger instead of a dedicated 100 W 20V 5A adapter with a 5A E-Marker cable).
- **`Fn + K` does not work under macOS**: Xiaomi's `Fn + K` performance hotkey depends on Windows WMI services and has no effect in Hackintosh. EC mode switching (`H_EC.STNM`) on AC/battery plug-unplug and wake is handled exclusively by `EFI/OC/ACPI/SSDT-PERF.aml`.
