#!/usr/bin/env python3
"""Sync macOS Core Location (locationd) on Hackintosh (itlwm).

Primary: Reads real nearby Wi-Fi BSSIDs directly from itlwm.kext via IOKit
(ItlNetworkUserClient) and resolves coordinates via Apple's Wi-Fi location
service (gs-loc-cn.apple.com / gs-loc.apple.com) — accurate to ~30m and
completely unaffected by roaming SIM IPs or VPN/proxies.

Fallback: Domestic IP geolocation (pconline + ip-api) if no nearby Wi-Fi
APs match Apple's database.

Writes macOS locationd simulation preference keys under _locationd's
current-host domain. Fully reversible via `reset`.
"""
import argparse
import ctypes
import fcntl
import json
import math
import os
from pathlib import Path
import platform
import stat
import struct
import subprocess
import sys
import time
import urllib.request

DOMAINS = ("com.apple.locationd", "com.apple.locationd.notbackedup")
KEYS = (
    "SimulatedLocationLatitude",
    "SimulatedLocationLongitude",
    "SimulatedLocationAccuracy",
)
STATE_DIR = Path("/var/db/com.redmibook.location-sync")
BACKUP_FILE = STATE_DIR / "original.json"
LAST_FILE = STATE_DIR / "last.json"
LOCK_FILE = STATE_DIR / "lock"

IOCTL_MASK = 0x800000
IOCTL_80211_SCAN = 9
IOCTL_80211_SCAN_RESULT = 10
K_IO_NO_SCAN_RESULT = 20008
NETWORK_INFO_SIZE = 88


def run(args, check=True, timeout=20):
    return subprocess.run(
        args,
        check=check,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        timeout=timeout,
    )


def get_locationd_uid():
    return run(["/usr/bin/id", "-u", "_locationd"]).stdout.strip()


def preference(domain, operation, key, value=None):
    uid = get_locationd_uid()
    args = [
        "/bin/launchctl",
        "asuser",
        uid,
        "/usr/bin/sudo",
        "-H",
        "-u",
        "_locationd",
        "/usr/bin/defaults",
        "-currentHost",
        operation,
        domain,
        key,
    ]
    if value is not None:
        args += ["-float", str(value)]
    result = run(args, check=False)
    if result.returncode:
        if operation in ("read", "delete") and "does not exist" in result.stderr.lower():
            return None
        raise RuntimeError(
            f"defaults {operation} {domain} {key} failed: {result.stderr.strip()}"
        )
    if operation == "read":
        number = float(result.stdout.strip())
        if not math.isfinite(number):
            raise RuntimeError(f"Invalid float in {domain} {key}: {result.stdout!r}")
        return number
    return None


def validate_location(latitude, longitude, accuracy):
    for name, value, low, high in (
        ("latitude", latitude, -90.0, 90.0),
        ("longitude", longitude, -180.0, 180.0),
        ("accuracy", accuracy, 1.0, 100000.0),
    ):
        if not math.isfinite(value) or not (low <= value <= high):
            raise ValueError(f"Invalid {name}: {value}")
    return (float(latitude), float(longitude), float(accuracy))


def ensure_state_dir():
    STATE_DIR.mkdir(mode=0o700, exist_ok=True)
    info = STATE_DIR.lstat()
    if (
        not stat.S_ISDIR(info.st_mode)
        or info.st_uid != 0
        or stat.S_IMODE(info.st_mode) != 0o700
    ):
        raise RuntimeError(f"{STATE_DIR} must be root-owned with mode 0700.")


def snapshot_prefs():
    return {
        domain: {key: preference(domain, "read", key) for key in KEYS}
        for domain in DOMAINS
    }


def save_original_backup(data):
    if BACKUP_FILE.exists():
        return
    fd = os.open(
        BACKUP_FILE, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600
    )
    with os.fdopen(fd, "w") as f:
        json.dump(data, f, indent=2)
        f.flush()
        os.fsync(f.fileno())


def read_original_backup():
    fd = os.open(BACKUP_FILE, os.O_RDONLY | os.O_NOFOLLOW)
    with os.fdopen(fd) as f:
        info = os.fstat(f.fileno())
        if info.st_uid != 0 or stat.S_IMODE(info.st_mode) != 0o600 or info.st_size > 8192:
            raise RuntimeError("Backup ownership, permissions, or size is invalid.")
        data = json.load(f)
    if set(data) != set(DOMAINS):
        raise RuntimeError("Invalid backup domains.")
    for values in data.values():
        if set(values) != set(KEYS):
            raise RuntimeError("Invalid backup keys.")
    return data


def save_last_state(info):
    tmp = STATE_DIR / "last.json.tmp"
    with open(tmp, "w") as f:
        json.dump(info, f, ensure_ascii=False, indent=2)
        f.flush()
        os.fsync(f.fileno())
    os.chmod(tmp, 0o600)
    os.replace(tmp, LAST_FILE)


def read_last_state():
    if not LAST_FILE.exists():
        return None
    try:
        with open(LAST_FILE) as f:
            return json.load(f)
    except Exception:
        return None


def apply_prefs(lat, lon, accuracy):
    values = {
        "SimulatedLocationLatitude": lat,
        "SimulatedLocationLongitude": lon,
        "SimulatedLocationAccuracy": accuracy,
    }
    for domain in DOMAINS:
        for key, val in values.items():
            preference(domain, "write", key, val)


def restore_prefs(data):
    for domain, values in data.items():
        for key, val in values.items():
            preference(domain, "delete" if val is None else "write", key, val)


def restart_locationd():
    run(["/usr/bin/killall", "-u", "root", "cfprefsd"], check=False)
    time.sleep(1.5)
    old_pids = set(run(["/usr/bin/pgrep", "-x", "locationd"], check=False).stdout.split())
    run(["/bin/launchctl", "kill", "SIGTERM", "system/com.apple.locationd"], check=False)
    for _ in range(50):
        cur_pids = set(
            run(["/usr/bin/pgrep", "-x", "locationd"], check=False).stdout.split()
        )
        if cur_pids and not old_pids.intersection(cur_pids):
            run(["/usr/bin/notifyutil", "-p", "com.apple.locationd/Prefs"], check=False)
            return
        time.sleep(0.1)
    raise RuntimeError("locationd did not restart in time.")


# --- itlwm IOKit BSSID scanner ---

def scan_itlwm_bssids(trigger_if_few=True):
    """Return list of (bssid_str, rssi_int) from itlwm.kext via ItlNetworkUserClient."""
    iokit = ctypes.cdll.LoadLibrary("/System/Library/Frameworks/IOKit.framework/IOKit")
    iokit.IOServiceMatching.argtypes = [ctypes.c_char_p]
    iokit.IOServiceMatching.restype = ctypes.c_void_p
    iokit.IOServiceGetMatchingService.argtypes = [ctypes.c_uint32, ctypes.c_void_p]
    iokit.IOServiceGetMatchingService.restype = ctypes.c_uint32
    iokit.IOServiceOpen.argtypes = [
        ctypes.c_uint32,
        ctypes.c_uint32,
        ctypes.c_uint32,
        ctypes.POINTER(ctypes.c_uint32),
    ]
    iokit.IOServiceOpen.restype = ctypes.c_int32
    iokit.IOServiceClose.argtypes = [ctypes.c_uint32]
    iokit.IOObjectRelease.argtypes = [ctypes.c_uint32]
    iokit.IOConnectCallStructMethod.argtypes = [
        ctypes.c_uint32,
        ctypes.c_uint32,
        ctypes.c_void_p,
        ctypes.c_size_t,
        ctypes.c_void_p,
        ctypes.POINTER(ctypes.c_size_t),
    ]
    iokit.IOConnectCallStructMethod.restype = ctypes.c_int32

    libc = ctypes.CDLL(None)
    libc.mach_task_self.restype = ctypes.c_uint32

    svc = iokit.IOServiceGetMatchingService(0, iokit.IOServiceMatching(b"itlwm"))
    if not svc:
        return []
    conn = ctypes.c_uint32(0)
    kr = iokit.IOServiceOpen(svc, libc.mach_task_self(), 0, ctypes.byref(conn))
    if kr != 0:
        iokit.IOObjectRelease(svc)
        return []

    def _read_all():
        buf = ctypes.create_string_buffer(NETWORK_INFO_SIZE)
        found = {}
        for _ in range(128):
            out_sz = ctypes.c_size_t(NETWORK_INFO_SIZE)
            rc = iokit.IOConnectCallStructMethod(
                conn.value, IOCTL_80211_SCAN_RESULT, None, 0, buf, ctypes.byref(out_sz)
            )
            if rc != 0:
                break
            raw = buf.raw
            _, rssi = struct.unpack_from("<hh", raw, 32)
            bssid_bytes = raw[36:42]
            if bssid_bytes == b"\x00" * 6:
                continue
            bssid = ":".join(f"{b:02x}" for b in bssid_bytes)
            if bssid not in found or rssi > found[bssid]:
                found[bssid] = rssi
        return sorted(found.items(), key=lambda item: item[1], reverse=True)

    try:
        aps = _read_all()
        if trigger_if_few and len(aps) < 2:
            scan_req = struct.pack("<I", 1)
            out_sz = ctypes.c_size_t(0)
            iokit.IOConnectCallStructMethod(
                conn.value,
                IOCTL_80211_SCAN | IOCTL_MASK,
                scan_req,
                len(scan_req),
                None,
                ctypes.byref(out_sz),
            )
            time.sleep(2.5)
            aps = _read_all()
        return aps[:20]
    finally:
        iokit.IOServiceClose(conn.value)
        iokit.IOObjectRelease(svc)


# --- Apple wloc (Wi-Fi BSSID geolocation) ---

def _pb_varint(n):
    out = bytearray()
    while True:
        b = n & 0x7F
        n >>= 7
        if n:
            out.append(b | 0x80)
        else:
            out.append(b)
            break
    return bytes(out)


def _pb_bytes(field, data):
    return _pb_varint((field << 3) | 2) + _pb_varint(len(data)) + data


def _pb_uint(field, val):
    return _pb_varint((field << 3) | 0) + _pb_varint(val)


def _read_varint(buf, i):
    shift = val = 0
    while i < len(buf):
        b = buf[i]
        i += 1
        val |= (b & 0x7F) << shift
        if not (b & 0x80):
            return val, i
        shift += 7
    raise ValueError("Truncated varint")


def _parse_pb_fields(buf):
    i = 0
    res = []
    while i < len(buf):
        tag, i = _read_varint(buf, i)
        f, wt = tag >> 3, tag & 7
        if wt == 0:
            v, i = _read_varint(buf, i)
            res.append((f, wt, v))
        elif wt == 2:
            ln, i = _read_varint(buf, i)
            res.append((f, wt, buf[i : i + ln]))
            i += ln
        elif wt == 1:
            res.append((f, wt, buf[i : i + 8]))
            i += 8
        elif wt == 5:
            res.append((f, wt, buf[i : i + 4]))
            i += 4
        else:
            break
    return res


def _normalize_bssid(mac):
    return ":".join(f"{int(p, 16):02x}" for p in mac.strip().split(":"))


def query_apple_wloc(aps):
    """Query Apple's Wi-Fi location database using scanned (bssid, rssi) list."""
    if not aps:
        return None
    rssi_map = {_normalize_bssid(b): r for b, r in aps}
    body = b"".join(_pb_bytes(2, _pb_bytes(1, b.encode())) for b, _ in aps)
    body += _pb_uint(3, 0) + _pb_uint(4, 1)

    def lstr(s):
        b = s.encode()
        return struct.pack(">H", len(b)) + b

    header = (
        b"\x00\x01"
        + lstr("zh_CN")
        + lstr("com.apple.locationd")
        + lstr("14.0.0")
        + b"\x00\x00\x00\x01"
        + struct.pack(">I", len(body))
    )
    payload = header + body

    endpoints = (
        "https://gs-loc-cn.apple.com/clls/wloc",
        "https://gs-loc.apple.com/clls/wloc",
    )
    for host in endpoints:
        for bypass in (True, False):
            try:
                opener = (
                    urllib.request.build_opener(urllib.request.ProxyHandler({}))
                    if bypass
                    else urllib.request.build_opener()
                )
                req = urllib.request.Request(
                    host,
                    data=payload,
                    headers={"Content-Type": "application/x-www-form-urlencoded"},
                    method="POST",
                )
                with opener.open(req, timeout=6) as resp:
                    raw = resp.read()
                if len(raw) <= 10:
                    continue
                matches = []
                for f, wt, val in _parse_pb_fields(raw[10:]):
                    if f != 2 or wt != 2:
                        continue
                    mac = ""
                    lat = lon = acc = None
                    for sf, swt, sval in _parse_pb_fields(val):
                        if sf == 1 and swt == 2:
                            mac = sval.decode(errors="replace")
                        elif sf == 2 and swt == 2:
                            for lf, _, lval in _parse_pb_fields(sval):
                                if lf == 1:
                                    if lval >= (1 << 63):
                                        lval -= 1 << 64
                                    lat = lval * 1e-8
                                elif lf == 2:
                                    if lval >= (1 << 63):
                                        lval -= 1 << 64
                                    lon = lval * 1e-8
                                elif lf == 3:
                                    acc = float(lval)
                    if (
                        lat is not None
                        and lon is not None
                        and -90.0 <= lat <= 90.0
                        and -180.0 <= lon <= 180.0
                        and not (lat == 0.0 and lon == 0.0)
                        and lat != -180.0
                    ):
                        norm_mac = _normalize_bssid(mac) if ":" in mac else mac
                        rssi = rssi_map.get(norm_mac, -90)
                        acc_val = acc if (acc and acc > 0) else 65.0
                        matches.append((lat, lon, acc_val, rssi))
                if not matches:
                    continue
                # RSSI + accuracy weighted centroid
                w_sum = lat_sum = lon_sum = 0.0
                for lat, lon, acc_val, rssi in matches:
                    w = (10.0 ** ((max(rssi, -100) + 100.0) / 20.0)) / max(acc_val, 15.0)
                    w_sum += w
                    lat_sum += lat * w
                    lon_sum += lon * w
                best_acc = min(m[2] for m in matches)
                return {
                    "latitude": lat_sum / w_sum,
                    "longitude": lon_sum / w_sum,
                    "accuracy": max(15.0, min(best_acc, 500.0)),
                    "matched_aps": len(matches),
                    "scanned_aps": len(aps),
                    "source": "itlwm+apple-wloc",
                }
            except Exception:
                continue
    return None


# --- IP geolocation fallback ---

def http_get(url, timeout=6, bypass_proxy=True, encoding="utf-8"):
    opener = (
        urllib.request.build_opener(urllib.request.ProxyHandler({}))
        if bypass_proxy
        else urllib.request.build_opener()
    )
    req = urllib.request.Request(
        url, headers={"User-Agent": "Mozilla/5.0 (Macintosh; Intel Mac OS X)"}
    )
    with opener.open(req, timeout=timeout) as resp:
        raw = resp.read()
    return raw.decode(encoding, errors="replace").strip()


def detect_location_ip():
    """Fallback IP geolocation via pconline (direct) + ip-api."""
    real_ip = None
    cn_label = ""
    try:
        text = http_get(
            "https://whois.pconline.com.cn/ipJson.jsp?json=true",
            timeout=5,
            bypass_proxy=True,
            encoding="gbk",
        )
        pc = json.loads(text)
        ip = (pc.get("ip") or "").strip()
        if ip:
            real_ip = ip
            parts = [pc.get("pro", ""), pc.get("city", ""), pc.get("region", "")]
            cn_label = " ".join(p for p in parts if p).strip()
    except Exception:
        pass

    target_url = (
        f"http://ip-api.com/json/{real_ip}?lang=zh-CN"
        if real_ip
        else "http://ip-api.com/json/?lang=zh-CN"
    )
    last_err = None
    for bypass in (True, False):
        try:
            data = json.loads(http_get(target_url, timeout=6, bypass_proxy=bypass))
            if data.get("status") == "success":
                return {
                    "latitude": float(data["lat"]),
                    "longitude": float(data["lon"]),
                    "accuracy": 1000.0,
                    "label": cn_label or data.get("city") or "ip",
                    "source": "ip-fallback",
                }
        except Exception as e:
            last_err = e
    raise RuntimeError(f"IP geolocation failed: {last_err}")


def detect_location():
    aps = scan_itlwm_bssids(trigger_if_few=True)
    wifi_loc = query_apple_wloc(aps)
    if wifi_loc:
        wifi_loc["label"] = f"wifi({wifi_loc['matched_aps']}/{wifi_loc['scanned_aps']} APs)"
        return wifi_loc
    return detect_location_ip()


def coords_close(a_lat, a_lon, b_lat, b_lon, tol=0.002):
    return abs(a_lat - b_lat) < tol and abs(a_lon - b_lon) < tol


def cmd_doctor():
    print("macOS:", platform.mac_ver()[0], "arch:", platform.machine())
    print("locationd running:", run(["/usr/bin/pgrep", "-x", "locationd"], check=False).returncode == 0)
    aps = scan_itlwm_bssids(trigger_if_few=True)
    print(f"itlwm scanned APs: {len(aps)}")
    loc = detect_location()
    print("Detected location:", json.dumps(loc, ensure_ascii=False))


def cmd_status():
    if os.geteuid() == 0:
        prefs = snapshot_prefs()
        print("Current locationd simulation prefs:")
        print(json.dumps(prefs, indent=2))
        last = read_last_state()
        if last:
            print("Last synced:", json.dumps(last, ensure_ascii=False, indent=2))
        print("Backup exists:", BACKUP_FILE.exists())
    else:
        print("Run with sudo to inspect _locationd preferences.")


def with_lock(fn):
    if os.geteuid() != 0:
        raise RuntimeError("This command requires root (run with sudo).")
    ensure_state_dir()
    fd = os.open(LOCK_FILE, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
    with os.fdopen(fd, "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        return fn()


def cmd_set(lat, lon, accuracy, label="manual", force=True):
    lat, lon, accuracy = validate_location(lat, lon, accuracy)

    def _do():
        cur = snapshot_prefs()
        save_original_backup(cur)
        cur_lat = cur[DOMAINS[0]]["SimulatedLocationLatitude"]
        cur_lon = cur[DOMAINS[0]]["SimulatedLocationLongitude"]
        if (
            not force
            and cur_lat is not None
            and cur_lon is not None
            and coords_close(cur_lat, cur_lon, lat, lon)
        ):
            print(f"Unchanged ({label}: {lat:.5f}, {lon:.5f}); skipping locationd restart.")
            return
        apply_prefs(lat, lon, accuracy)
        restart_locationd()
        save_last_state(
            {
                "latitude": lat,
                "longitude": lon,
                "accuracy": accuracy,
                "label": label,
                "updated_at": time.strftime("%Y-%m-%d %H:%M:%S"),
            }
        )
        print(f"Applied location ({label}): lat={lat:.5f}, lon={lon:.5f}, acc={accuracy:.0f}m")

    with_lock(_do)


def cmd_auto(force=False, wait_network=0):
    deadline = time.time() + max(0, wait_network)
    last_err = None
    while True:
        try:
            loc = detect_location()
            break
        except Exception as e:
            last_err = e
            if time.time() >= deadline:
                raise RuntimeError(f"Auto-detect failed: {last_err}")
            time.sleep(3)
    label = f"{loc['source']}:{loc.get('label', '')}"
    cmd_set(loc["latitude"], loc["longitude"], loc["accuracy"], label=label, force=force)


def cmd_reset():
    def _do():
        if not BACKUP_FILE.exists():
            print("No saved backup to reset; preferences left unchanged.")
            return
        restore_prefs(read_original_backup())
        restart_locationd()
        BACKUP_FILE.unlink(missing_ok=True)
        LAST_FILE.unlink(missing_ok=True)
        print("Restored original locationd preferences and restarted locationd.")

    with_lock(_do)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("doctor", help="check environment and test Wi-Fi/IP geolocation")
    sub.add_parser("status", help="show current locationd simulation prefs (sudo)")
    s = sub.add_parser("set", help="set manual coordinates (sudo)")
    s.add_argument("--latitude", type=float, required=True)
    s.add_argument("--longitude", type=float, required=True)
    s.add_argument("--accuracy", type=float, default=50.0)
    a = sub.add_parser("auto", help="auto-detect via itlwm Wi-Fi BSSID (or IP fallback) and sync to locationd (sudo)")
    a.add_argument("--force", action="store_true", help="force restart even if unchanged")
    a.add_argument("--wait-network", type=int, default=0, help="seconds to retry if offline")
    sub.add_parser("reset", help="restore original locationd preferences (sudo)")

    args = p.parse_args(argv)
    if args.cmd == "doctor":
        cmd_doctor()
    elif args.cmd == "status":
        cmd_status()
    elif args.cmd == "set":
        cmd_set(args.latitude, args.longitude, args.accuracy, force=True)
    elif args.cmd == "auto":
        cmd_auto(force=args.force, wait_network=args.wait_network)
    elif args.cmd == "reset":
        cmd_reset()


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        sys.exit(1)
