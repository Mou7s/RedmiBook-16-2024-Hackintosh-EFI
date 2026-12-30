# Location Services Fix for `itlwm` (macOS 26.7.3)

Because `itlwm.kext` exposes Wi-Fi as an Ethernet interface (`en0`) without a native `CWInterface`, macOS location services hit two separate checks:

1. **`locationd` (`LocationCapable.kext`)**: `_CLDaemonGetLocationServicesCapable` queries `CLWifiService::syncgetIsAvailable`, logs `WifiService, interface invalid`, and returns `false` — causing `MKLocationErrorDomain Code=4`.
   - `tools/location-capable/` builds a Lilu plugin (`org.redmibook.LocationCapable`) that hooks `_cs_validate_page` and `_cs_validate_range` in memory and patches `_CLDaemonGetLocationServicesCapable` to take the return-`YES` branch without modifying the system volume / SSV.
   - Note: the byte pattern in `tools/location-capable/LocationCapable.cpp` targets macOS 26.7.3 (`25G342`) `/usr/libexec/locationd`. If a future macOS update changes that function, update `kLocdFind` / `kPageOffset` and rebuild (a mismatch will not prevent booting).
2. **`MapKit` (`MapsIgnoreDisabledWifi`)**: Apps such as Apple Maps call `+[MKLocationManager setCanMonitorWiFiStatus:YES]`, see `isWiFiEnabled == NO`, and fail with `MKLocationErrorDomain Code=3` ("Turn on Wi-Fi...").
   - MapKit natively checks the `MapsIgnoreDisabledWifi` user default before failing. Setting it globally via `defaults write -g MapsIgnoreDisabledWifi -bool true` clears this check for MapKit apps.

## Coordinate Sync (`com.redmibook.location-sync`)

`location_sync.py` reads nearby Wi-Fi BSSIDs from `itlwm.kext` via IOKit (`ItlNetworkUserClient`), resolves coordinates via Apple's `gs-loc-cn.apple.com` / `gs-loc.apple.com` (falling back to IP geolocation if needed), and writes `_locationd`'s simulated location keys.

`watcher.m` triggers sync on:
- Boot (`boot`)
- System wake (`system-wake`)
- Display wake / lid open (`display-wake`, via `IODisplayWrangler`)
- Screen unlock (`screen-unlock`)
- Network becoming reachable (`network-up`, via `nw_path_monitor`)

When coordinates have not changed, `locationd` is not restarted.

## Install / Uninstall / Status

```bash
sudo bash tools/location-sync/manage.sh install
bash tools/location-sync/manage.sh status
sudo bash tools/location-sync/manage.sh uninstall
```

`install` compiles and enables `com.redmibook.location-sync` and sets `MapsIgnoreDisabledWifi = true` globally for the invoking user (`SUDO_USER`). `uninstall` removes the daemon, deletes the global default, and restores original `_locationd` preferences.
