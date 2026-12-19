//
// PMProbe.cpp
// Pure IOService diagnostic & safe tuning kext for Intel RAPL/Power MSRs
// and MCHBAR MMIO power-limit registers (debug.pmprobe.*).
//

#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOService.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <i386/proc_reg.h>
#include <libkern/c++/OSIterator.h>
#include <libkern/c++/OSObject.h>
#include <libkern/libkern.h>
#include <pexpert/pexpert.h>
#include <sys/errno.h>
#include <sys/sysctl.h>

// MSR addresses
static constexpr uint32_t kMsrTemperatureTarget   = 0x1A2;
static constexpr uint32_t kMsrPowerCtl            = 0x1FC;
static constexpr uint32_t kMsrVrCurrentConfig     = 0x601;
static constexpr uint32_t kMsrRaplPowerUnit       = 0x606;
static constexpr uint32_t kMsrPkgPowerLimit       = 0x610;
static constexpr uint32_t kMsrPerfLimitReasons    = 0x64F;
static constexpr uint32_t kMsrPlatformPowerLimit  = 0x65C;

// PCI 0:0.0 MCHBAR config offsets & mask
static constexpr IOByteCount kPciMchbarLoOffset   = 0x48;
static constexpr IOByteCount kPciMchbarHiOffset   = 0x4C;
static constexpr uint64_t kMchbarPhysMask         = 0x0000007FFFFE0000ULL;
static constexpr uint64_t kMchbarPageOffset       = 0x5000ULL;
static constexpr IOByteCount kMchbarPageSize      = 0x1000;
static constexpr uint32_t kMchbarReg59A0          = 0x59A0;
static constexpr uint32_t kMchbarReg59A4          = 0x59A4;

// Limits for debug.pmprobe.psys_pl1_w / psys_pl2_w
static constexpr int kPsysPl1MinWatts             = 5;
static constexpr int kPsysPl1MaxWatts             = 120;
static constexpr int kPsysDefaultPl1Watts         = 90;
static constexpr int kPsysDefaultPl2Watts         = 100;

// Bit definitions
static constexpr uint64_t kRaplPlMask             = 0x7FFFULL;       // [14:0]
static constexpr uint64_t kRaplEnableBit          = (1ULL << 15);    // [15]
static constexpr uint64_t kRaplClampBit           = (1ULL << 16);    // [16]
static constexpr uint64_t kRaplPl2Shift           = 32;
static constexpr uint64_t kRaplPl2Mask            = (0x7FFFULL << 32); // [46:32]
static constexpr uint64_t kRaplPl2EnableBit       = (1ULL << 47);    // [47]
static constexpr uint64_t kRaplPl2ClampBit        = (1ULL << 48);    // [48]
static constexpr uint64_t kRaplLockBit            = (1ULL << 63);    // [63]
static constexpr uint32_t kMchbarPl2LockBit       = (1U << 31);      // [31] of 0x59A4
static constexpr uint64_t kPowerCtlBdProchotBit   = (1ULL << 0);     // [0]
static constexpr uint64_t kPowerCtlEeTurboOffBit  = (1ULL << 19);    // [19]
static constexpr uint64_t kPerfLimitLogMask       = 0x00000000FFFF0000ULL; // [31:16]

static IOLock *gLock = nullptr;
static IOPCIDevice *gMchcDev = nullptr;

// ---- Safe MSR helpers ----

static inline bool safeRdmsr(uint32_t msr, uint64_t *out) {
    uint32_t lo = 0;
    uint32_t hi = 0;
    if (rdmsr_carefully(msr, &lo, &hi) != 0) {
        return false;
    }
    *out = ((uint64_t)hi << 32) | (uint64_t)lo;
    return true;
}

static inline bool safeWrmsr(uint32_t msr, uint64_t val) {
    // Confirm the MSR exists and does not #GP on read before writing.
    uint64_t probe = 0;
    if (!safeRdmsr(msr, &probe)) {
        return false;
    }
    wrmsr64(msr, val);
    return true;
}

static uint32_t readUnitWDiv(bool *ok) {
    uint64_t val = 0;
    if (!safeRdmsr(kMsrRaplPowerUnit, &val)) {
        if (ok) *ok = false;
        return 0;
    }
    if (ok) *ok = true;
    uint32_t shift = (uint32_t)(val & 0xFULL);
    if (shift > 15) {
        // Sanity clamp to avoid overflow
        if (ok) *ok = false;
        return 0;
    }
    return 1U << shift;
}

// Formats raw power limit value into "whole.frac" (milliwatts truncated to 0.001W)
// using pure integer arithmetic (no floating point in kernel).
static void formatWatts(uint32_t raw, uint32_t div, char *buf, size_t len) {
    if (div == 0) {
        snprintf(buf, len, "?");
        return;
    }
    uint32_t whole = raw / div;
    uint32_t rem = raw % div;
    uint32_t milli = (rem * 1000U) / div;
    if (milli == 0) {
        snprintf(buf, len, "%uW", whole);
    } else {
        snprintf(buf, len, "%u.%03uW", whole, milli);
    }
}

// Decodes MSR 0x64F active/log bitmask into a short space-separated tag string.
static void decode64FBits(uint16_t bits, char *buf, size_t len) {
    static const struct {
        uint8_t bit;
        const char *name;
    } kNames[] = {
        { 0,  "PROCHOT" },
        { 1,  "THERM" },
        { 2,  "RSVD2" },
        { 3,  "RSVD3" },
        { 4,  "RESID" },
        { 5,  "RATL" },
        { 6,  "VR_THM" },
        { 7,  "VR_TDC" },
        { 8,  "OTHER" },
        { 9,  "RSVD9" },
        { 10, "PL1/2" },
        { 11, "PL4" },
        { 12, "TURBO_ATT" },
        { 13, "RSVD13" },
        { 14, "RSVD14" },
        { 15, "RSVD15" },
    };

    if (len == 0) return;
    buf[0] = '\0';
    size_t pos = 0;

    if (bits == 0) {
        snprintf(buf, len, "none");
        return;
    }

    for (size_t i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
        if (bits & (1U << kNames[i].bit)) {
            int n = snprintf(buf + pos, len - pos, "%s%s", (pos > 0) ? "," : "", kNames[i].name);
            if (n <= 0 || (size_t)n >= len - pos) break;
            pos += (size_t)n;
        }
    }
}

// ---- PCI 0:0.0 / MCHBAR helpers ----

static IOPCIDevice *findHostBridge(void) {
    auto matchList = [&](OSDictionary *matching) -> IOPCIDevice * {
        if (!matching) return nullptr;
        OSIterator *iter = IOService::getMatchingServices(matching);
        // getMatchingServices consumes the reference to matching.
        if (!iter) return nullptr;

        IOPCIDevice *found = nullptr;
        OSObject *obj = nullptr;
        while ((obj = iter->getNextObject()) != nullptr) {
            IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, obj);
            if (!pci) continue;
            if (pci->getBusNumber() == 0 &&
                pci->getDeviceNumber() == 0 &&
                pci->getFunctionNumber() == 0) {
                pci->retain();
                found = pci;
                break;
            }
        }
        iter->release();
        return found;
    };

    IOPCIDevice *dev = matchList(IOService::nameMatching("MCHC"));
    if (dev) return dev;
    return matchList(IOService::serviceMatching("IOPCIDevice"));
}

static IOPCIDevice *getMchcDeviceLocked(void) {
    if (!gMchcDev) {
        gMchcDev = findHostBridge();
    }
    return gMchcDev;
}

static bool readMchbarConfig(uint64_t *physBaseOut, uint32_t *loOut, uint32_t *hiOut, bool *enabledOut) {
    IOPCIDevice *dev = nullptr;
    IOLockLock(gLock);
    dev = getMchcDeviceLocked();
    if (dev) dev->retain();
    IOLockUnlock(gLock);

    if (!dev) {
        return false;
    }

    uint32_t lo = dev->extendedConfigRead32(kPciMchbarLoOffset);
    uint32_t hi = dev->extendedConfigRead32(kPciMchbarHiOffset);
    dev->release();

    uint64_t raw = ((uint64_t)hi << 32) | (uint64_t)lo;
    if (loOut) *loOut = lo;
    if (hiOut) *hiOut = hi;
    if (enabledOut) *enabledOut = ((lo & 1U) != 0);
    if (physBaseOut) *physBaseOut = raw & kMchbarPhysMask;
    return true;
}

static bool readMchbarReg32(uint32_t regOffset, uint32_t *valOut, uint64_t *physBaseOut) {
    uint64_t base = 0;
    uint32_t lo = 0, hi = 0;
    bool enabled = false;

    if (!readMchbarConfig(&base, &lo, &hi, &enabled)) {
        return false;
    }
    if (physBaseOut) *physBaseOut = base;
    if (!enabled || base == 0) {
        return false;
    }

    uint64_t pagePhys = base | kMchbarPageOffset;
    uint32_t pageOff = regOffset & 0xFFFU;

    IOMemoryDescriptor *desc = IOMemoryDescriptor::withPhysicalAddress(
        pagePhys, kMchbarPageSize, kIODirectionIn);
    if (!desc) {
        return false;
    }

    IOMemoryMap *map = desc->map(kIOMapInhibitCache);
    if (!map) {
        desc->release();
        return false;
    }

    IOVirtualAddress vaddr = map->getVirtualAddress();
    if (vaddr == 0) {
        map->unmap();
        map->release();
        desc->release();
        return false;
    }

    volatile uint32_t *ptr = (volatile uint32_t *)(uintptr_t)(vaddr + pageOff);
    uint32_t val = *ptr;

    map->unmap();
    map->release();
    desc->release();

    *valOut = val;
    return true;
}

// ---- String sysctl helper ----

static int outString(struct sysctl_req *req, const char *str) {
    return sysctl_io_string(req, const_cast<char *>(str), strlen(str) + 1, 0, nullptr);
}

// ---- Sysctl handlers (all live hardware reads, no caching) ----

static int handleUnitWDiv SYSCTL_HANDLER_ARGS {
    (void)oidp; (void)arg1; (void)arg2;
    if (req->newptr != 0) return EPERM;

    bool ok = false;
    int div = (int)readUnitWDiv(&ok);
    if (!ok) return EIO;
    return sysctl_handle_int(oidp, &div, 0, req);
}

static int formatPowerLimitMsr(uint32_t msr, char *buf, size_t bufLen) {
    bool okDiv = false;
    uint32_t div = readUnitWDiv(&okDiv);
    uint64_t val = 0;
    if (!safeRdmsr(msr, &val)) {
        snprintf(buf, bufLen, "unreadable (GP)");
        return 0;
    }
    uint32_t lo = (uint32_t)(val & 0xFFFFFFFFULL);
    uint32_t hi = (uint32_t)(val >> 32);

    uint32_t pl1Raw = (uint32_t)(val & kRaplPlMask);
    uint32_t pl1En  = (uint32_t)((val >> 15) & 1ULL);
    uint32_t pl1Cl  = (uint32_t)((val >> 16) & 1ULL);

    uint32_t pl2Raw = (uint32_t)((val >> 32) & kRaplPlMask);
    uint32_t pl2En  = (uint32_t)((val >> 47) & 1ULL);
    uint32_t pl2Cl  = (uint32_t)((val >> 48) & 1ULL);

    uint32_t lock   = (uint32_t)((val >> 63) & 1ULL);

    char pl1Str[24], pl2Str[24];
    formatWatts(pl1Raw, okDiv ? div : 0, pl1Str, sizeof(pl1Str));
    formatWatts(pl2Raw, okDiv ? div : 0, pl2Str, sizeof(pl2Str));

    snprintf(buf, bufLen,
             "0x%08x:0x%08x PL1=%s(en=%u,cl=%u) PL2=%s(en=%u,cl=%u) lock=%u",
             lo, hi, pl1Str, pl1En, pl1Cl, pl2Str, pl2En, pl2Cl, lock);
    return 0;
}

static int handleMsr610 SYSCTL_HANDLER_ARGS {
    (void)oidp; (void)arg1; (void)arg2;
    if (req->newptr != 0) return EPERM;
    char buf[160];
    formatPowerLimitMsr(kMsrPkgPowerLimit, buf, sizeof(buf));
    return outString(req, buf);
}

static int handleMsr65C SYSCTL_HANDLER_ARGS {
    (void)oidp; (void)arg1; (void)arg2;
    if (req->newptr != 0) return EPERM;
    char buf[160];
    formatPowerLimitMsr(kMsrPlatformPowerLimit, buf, sizeof(buf));
    return outString(req, buf);
}

static int handleMsr601 SYSCTL_HANDLER_ARGS {
    (void)oidp; (void)arg1; (void)arg2;
    if (req->newptr != 0) return EPERM;
    char buf[96];
    uint64_t val = 0;
    if (!safeRdmsr(kMsrVrCurrentConfig, &val)) {
        snprintf(buf, sizeof(buf), "unreadable (GP)");
    } else {
        uint32_t lo = (uint32_t)(val & 0xFFFFFFFFULL);
        uint32_t hi = (uint32_t)(val >> 32);
        snprintf(buf, sizeof(buf), "0x%08x:0x%08x", lo, hi);
    }
    return outString(req, buf);
}

static int handleMsr64F SYSCTL_HANDLER_ARGS {
    (void)oidp; (void)arg1; (void)arg2;
    if (req->newptr != 0) return EPERM;
    char buf[256];
    uint64_t val = 0;
    if (!safeRdmsr(kMsrPerfLimitReasons, &val)) {
        snprintf(buf, sizeof(buf), "unreadable (GP)");
    } else {
        uint32_t lo = (uint32_t)(val & 0xFFFFFFFFULL);
        uint32_t hi = (uint32_t)(val >> 32);
        uint16_t active = (uint16_t)(lo & 0xFFFFU);
        uint16_t log    = (uint16_t)((lo >> 16) & 0xFFFFU);
        char actStr[96], logStr[96];
        decode64FBits(active, actStr, sizeof(actStr));
        decode64FBits(log, logStr, sizeof(logStr));
        snprintf(buf, sizeof(buf), "0x%08x:0x%08x active=[%s] log=[%s]",
                 lo, hi, actStr, logStr);
    }
    return outString(req, buf);
}

static int handleMsr1FC SYSCTL_HANDLER_ARGS {
    (void)oidp; (void)arg1; (void)arg2;
    if (req->newptr != 0) return EPERM;
    char buf[128];
    uint64_t val = 0;
    if (!safeRdmsr(kMsrPowerCtl, &val)) {
        snprintf(buf, sizeof(buf), "unreadable (GP)");
    } else {
        uint32_t lo = (uint32_t)(val & 0xFFFFFFFFULL);
        uint32_t hi = (uint32_t)(val >> 32);
        uint32_t bdprochot = (uint32_t)(val & kPowerCtlBdProchotBit);
        uint32_t eetOff    = (uint32_t)((val & kPowerCtlEeTurboOffBit) ? 1U : 0U);
        snprintf(buf, sizeof(buf), "0x%08x:0x%08x bdprochot=%u eet_off=%u",
                 lo, hi, bdprochot, eetOff);
    }
    return outString(req, buf);
}

static int handleMsr1A2 SYSCTL_HANDLER_ARGS {
    (void)oidp; (void)arg1; (void)arg2;
    if (req->newptr != 0) return EPERM;
    char buf[128];
    uint64_t val = 0;
    if (!safeRdmsr(kMsrTemperatureTarget, &val)) {
        snprintf(buf, sizeof(buf), "unreadable (GP)");
    } else {
        uint32_t lo = (uint32_t)(val & 0xFFFFFFFFULL);
        uint32_t hi = (uint32_t)(val >> 32);
        uint32_t tjmax     = (lo >> 16) & 0xFFU;
        uint32_t tccOffset = (lo >> 24) & 0x3FU;
        snprintf(buf, sizeof(buf), "0x%08x:0x%08x tjmax=%u tcc_offset=%u",
                 lo, hi, tjmax, tccOffset);
    }
    return outString(req, buf);
}

static int handleMchbarPhys SYSCTL_HANDLER_ARGS {
    (void)oidp; (void)arg1; (void)arg2;
    if (req->newptr != 0) return EPERM;
    char buf[128];
    uint64_t base = 0;
    uint32_t lo = 0, hi = 0;
    bool enabled = false;
    if (!readMchbarConfig(&base, &lo, &hi, &enabled)) {
        snprintf(buf, sizeof(buf), "pci_0_0_0_not_found");
    } else {
        snprintf(buf, sizeof(buf), "0x%016llx en=%u raw=0x%08x:0x%08x",
                 (unsigned long long)base, enabled ? 1U : 0U, lo, hi);
    }
    return outString(req, buf);
}

static int handleMchbar59A0 SYSCTL_HANDLER_ARGS {
    (void)oidp; (void)arg1; (void)arg2;
    if (req->newptr != 0) return EPERM;
    char buf[128];
    bool okDiv = false;
    uint32_t div = readUnitWDiv(&okDiv);
    uint32_t reg = 0;
    uint64_t base = 0;
    if (!readMchbarReg32(kMchbarReg59A0, &reg, &base)) {
        snprintf(buf, sizeof(buf), "unreadable (mchbar=0x%llx)", (unsigned long long)base);
    } else {
        uint32_t raw = reg & 0x7FFFU;
        uint32_t en  = (reg >> 15) & 1U;
        uint32_t cl  = (reg >> 16) & 1U;
        char wStr[24];
        formatWatts(raw, okDiv ? div : 0, wStr, sizeof(wStr));
        snprintf(buf, sizeof(buf), "0x%08x PL1=%s en=%u cl=%u", reg, wStr, en, cl);
    }
    return outString(req, buf);
}

static int handleMchbar59A4 SYSCTL_HANDLER_ARGS {
    (void)oidp; (void)arg1; (void)arg2;
    if (req->newptr != 0) return EPERM;
    char buf[128];
    bool okDiv = false;
    uint32_t div = readUnitWDiv(&okDiv);
    uint32_t reg = 0;
    uint64_t base = 0;
    if (!readMchbarReg32(kMchbarReg59A4, &reg, &base)) {
        snprintf(buf, sizeof(buf), "unreadable (mchbar=0x%llx)", (unsigned long long)base);
    } else {
        uint32_t raw  = reg & 0x7FFFU;
        uint32_t en   = (reg >> 15) & 1U;
        uint32_t cl   = (reg >> 16) & 1U;
        uint32_t lock = (reg & kMchbarPl2LockBit) ? 1U : 0U;
        char wStr[24];
        formatWatts(raw, okDiv ? div : 0, wStr, sizeof(wStr));
        snprintf(buf, sizeof(buf), "0x%08x PL2=%s en=%u cl=%u lock=%u", reg, wStr, en, cl, lock);
    }
    return outString(req, buf);
}

// ---- Root-only writable sysctl handlers ----

static int applyPsysPl(bool isPl2, int watts) {
    if (watts < kPsysPl1MinWatts || watts > kPsysPl1MaxWatts) {
        return EINVAL;
    }
    bool okDiv = false;
    uint32_t div = readUnitWDiv(&okDiv);
    if (!okDiv || div == 0) {
        return EIO;
    }
    uint64_t raw = (uint64_t)watts * (uint64_t)div;
    if (raw > kRaplPlMask) {
        return EINVAL;
    }

    IOLockLock(gLock);
    uint64_t live = 0;
    if (!safeRdmsr(kMsrPlatformPowerLimit, &live)) {
        IOLockUnlock(gLock);
        return EIO;
    }
    if (live & kRaplLockBit) {
        IOLockUnlock(gLock);
        return EPERM;
    }

    uint64_t next = live;
    if (!isPl2) {
        // Update PL1 [14:0], set Enable [15], clear Clamp [16]; preserve PL2 & time windows.
        next = (live & ~(kRaplPlMask | kRaplClampBit)) | raw | kRaplEnableBit;
    } else {
        // Update PL2 [46:32], set Enable [47], clear Clamp [48]; preserve PL1 & time windows.
        next = (live & ~(kRaplPl2Mask | kRaplPl2ClampBit)) | (raw << kRaplPl2Shift) | kRaplPl2EnableBit;
    }
    bool wrote = safeWrmsr(kMsrPlatformPowerLimit, next);
    uint64_t verify = 0;
    bool readback = wrote && safeRdmsr(kMsrPlatformPowerLimit, &verify);
    IOLockUnlock(gLock);

    if (!wrote || !readback) {
        return EIO;
    }
    IOLog("PMProbe: psys_pl%d_w set %dW (div=%u) 0x%016llx -> 0x%016llx\n",
          isPl2 ? 2 : 1, watts, div, (unsigned long long)live, (unsigned long long)verify);
    return 0;
}

static int handlePsysPl1W SYSCTL_HANDLER_ARGS {
    (void)arg1; (void)arg2;
    bool okDiv = false;
    uint32_t div = readUnitWDiv(&okDiv);
    uint64_t cur = 0;
    bool okMsr = safeRdmsr(kMsrPlatformPowerLimit, &cur);

    int val = -1;
    if (okDiv && div > 0 && okMsr && !(cur & kRaplLockBit)) {
        val = (int)((cur & kRaplPlMask) / div);
    }

    int err = sysctl_handle_int(oidp, &val, 0, req);
    if (err != 0 || req->newptr == 0) {
        return err;
    }
    return applyPsysPl(false, val);
}

static int handlePsysPl2W SYSCTL_HANDLER_ARGS {
    (void)arg1; (void)arg2;
    bool okDiv = false;
    uint32_t div = readUnitWDiv(&okDiv);
    uint64_t cur = 0;
    bool okMsr = safeRdmsr(kMsrPlatformPowerLimit, &cur);

    int val = -1;
    if (okDiv && div > 0 && okMsr && !(cur & kRaplLockBit)) {
        val = (int)(((cur >> kRaplPl2Shift) & kRaplPlMask) / div);
    }

    int err = sysctl_handle_int(oidp, &val, 0, req);
    if (err != 0 || req->newptr == 0) {
        return err;
    }
    return applyPsysPl(true, val);
}

static int handleClearBdProchot SYSCTL_HANDLER_ARGS {
    (void)arg1; (void)arg2;
    uint64_t cur = 0;
    bool ok = safeRdmsr(kMsrPowerCtl, &cur);
    int val = ok ? (int)(cur & kPowerCtlBdProchotBit) : -1;

    int err = sysctl_handle_int(oidp, &val, 0, req);
    if (err != 0 || req->newptr == 0) {
        return err;
    }

    if (val != 1) {
        return EINVAL;
    }
    if (!ok) {
        return EIO;
    }

    IOLockLock(gLock);
    uint64_t live = 0;
    if (!safeRdmsr(kMsrPowerCtl, &live)) {
        IOLockUnlock(gLock);
        return EIO;
    }
    uint64_t next = live & ~kPowerCtlBdProchotBit;
    bool wrote = safeWrmsr(kMsrPowerCtl, next);
    uint64_t verify = 0;
    bool readback = wrote && safeRdmsr(kMsrPowerCtl, &verify);
    IOLockUnlock(gLock);

    if (!wrote || !readback) {
        return EIO;
    }
    IOLog("PMProbe: clear_bdprochot 0x%016llx -> 0x%016llx\n",
          (unsigned long long)live, (unsigned long long)verify);
    return 0;
}

static int handleClear64FLog SYSCTL_HANDLER_ARGS {
    (void)arg1; (void)arg2;
    uint64_t cur = 0;
    bool ok = safeRdmsr(kMsrPerfLimitReasons, &cur);
    int val = ok ? (int)((cur & kPerfLimitLogMask) >> 16) : -1;

    int err = sysctl_handle_int(oidp, &val, 0, req);
    if (err != 0 || req->newptr == 0) {
        return err;
    }

    if (val != 1) {
        return EINVAL;
    }
    if (!ok) {
        return EIO;
    }

    IOLockLock(gLock);
    uint64_t live = 0;
    if (!safeRdmsr(kMsrPerfLimitReasons, &live)) {
        IOLockUnlock(gLock);
        return EIO;
    }
    // Sticky log bits [31:16] on IA32_PERF_LIMIT_REASONS are RW0C (write 0 to clear).
    uint64_t next = live & ~kPerfLimitLogMask;
    bool wrote = safeWrmsr(kMsrPerfLimitReasons, next);
    uint64_t verify = 0;
    bool readback = wrote && safeRdmsr(kMsrPerfLimitReasons, &verify);
    IOLockUnlock(gLock);

    if (!wrote || !readback) {
        return EIO;
    }
    IOLog("PMProbe: clear_64f_log 0x%016llx -> 0x%016llx\n",
          (unsigned long long)live, (unsigned long long)verify);
    return 0;
}

// ---- Sysctl OID tree: debug.pmprobe.* ----

SYSCTL_NODE(_debug, OID_AUTO, pmprobe, CTLFLAG_RW | CTLFLAG_LOCKED, nullptr,
            "Live Intel RAPL/Power MSR and MCHBAR probe");

SYSCTL_PROC(_debug_pmprobe, OID_AUTO, unit_w_div,
            CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_LOCKED,
            nullptr, 0, handleUnitWDiv, "I",
            "RAPL power unit divisor from MSR 0x606[3:0]");

SYSCTL_PROC(_debug_pmprobe, OID_AUTO, msr_610,
            CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
            nullptr, 0, handleMsr610, "A",
            "Live MSR_PKG_POWER_LIMIT (0x610)");

SYSCTL_PROC(_debug_pmprobe, OID_AUTO, msr_65c,
            CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
            nullptr, 0, handleMsr65C, "A",
            "Live MSR_PLATFORM_POWER_LIMIT (0x65C)");

SYSCTL_PROC(_debug_pmprobe, OID_AUTO, msr_601,
            CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
            nullptr, 0, handleMsr601, "A",
            "Live VR_CURRENT_CONFIG (0x601)");

SYSCTL_PROC(_debug_pmprobe, OID_AUTO, msr_64f,
            CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
            nullptr, 0, handleMsr64F, "A",
            "Live IA32_PERF_LIMIT_REASONS (0x64F)");

SYSCTL_PROC(_debug_pmprobe, OID_AUTO, msr_1fc,
            CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
            nullptr, 0, handleMsr1FC, "A",
            "Live MSR_POWER_CTL (0x1FC)");

SYSCTL_PROC(_debug_pmprobe, OID_AUTO, msr_1a2,
            CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
            nullptr, 0, handleMsr1A2, "A",
            "Live MSR_TEMPERATURE_TARGET (0x1A2)");

SYSCTL_PROC(_debug_pmprobe, OID_AUTO, mchbar_phys,
            CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
            nullptr, 0, handleMchbarPhys, "A",
            "Live MCHBAR physical address from PCI 0:0.0 0x48:0x4C");

SYSCTL_PROC(_debug_pmprobe, OID_AUTO, mchbar_59a0,
            CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
            nullptr, 0, handleMchbar59A0, "A",
            "Live MCHBAR+0x59A0 MMIO 32-bit PL1");

SYSCTL_PROC(_debug_pmprobe, OID_AUTO, mchbar_59a4,
            CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
            nullptr, 0, handleMchbar59A4, "A",
            "Live MCHBAR+0x59A4 MMIO 32-bit PL2");

// Root-only writable OIDs (no CTLFLAG_ANYBODY)
SYSCTL_PROC(_debug_pmprobe, OID_AUTO, psys_pl1_w,
            CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED,
            nullptr, 0, handlePsysPl1W, "I",
            "Set MSR 0x65C PSys PL1 watts (5..120, root-only, unlocked)");

SYSCTL_PROC(_debug_pmprobe, OID_AUTO, psys_pl2_w,
            CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED,
            nullptr, 0, handlePsysPl2W, "I",
            "Set MSR 0x65C PSys PL2 watts (5..120, root-only, unlocked)");

SYSCTL_PROC(_debug_pmprobe, OID_AUTO, clear_bdprochot,
            CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED,
            nullptr, 0, handleClearBdProchot, "I",
            "Write 1 to clear BD PROCHOT bit 0 in MSR 0x1FC (root-only)");

SYSCTL_PROC(_debug_pmprobe, OID_AUTO, clear_64f_log,
            CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED,
            nullptr, 0, handleClear64FLog, "I",
            "Write 1 to clear sticky log bits [31:16] in MSR 0x64F (root-only)");

static struct sysctl_oid *const kChildOids[] = {
    &sysctl__debug_pmprobe_unit_w_div,
    &sysctl__debug_pmprobe_msr_610,
    &sysctl__debug_pmprobe_msr_65c,
    &sysctl__debug_pmprobe_msr_601,
    &sysctl__debug_pmprobe_msr_64f,
    &sysctl__debug_pmprobe_msr_1fc,
    &sysctl__debug_pmprobe_msr_1a2,
    &sysctl__debug_pmprobe_mchbar_phys,
    &sysctl__debug_pmprobe_mchbar_59a0,
    &sysctl__debug_pmprobe_mchbar_59a4,
    &sysctl__debug_pmprobe_psys_pl1_w,
    &sysctl__debug_pmprobe_psys_pl2_w,
    &sysctl__debug_pmprobe_clear_bdprochot,
    &sysctl__debug_pmprobe_clear_64f_log,
};

// ---- IOService class ----

class PMProbe : public IOService {
    OSDeclareDefaultStructors(PMProbe)

public:
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
};

#define super IOService
OSDefineMetaClassAndStructors(PMProbe, IOService)

bool PMProbe::start(IOService *provider) {
    if (!super::start(provider)) {
        return false;
    }

    gLock = IOLockAlloc();
    if (!gLock) {
        IOLog("PMProbe: failed to allocate lock\n");
        return false;
    }

    // Attempt initial host-bridge lookup; if not yet published, reads retry lazily.
    gMchcDev = findHostBridge();

    sysctl_register_oid(&sysctl__debug_pmprobe);
    for (size_t i = 0; i < sizeof(kChildOids) / sizeof(kChildOids[0]); i++) {
        sysctl_register_oid(kChildOids[i]);
    }

    // Auto-unlock MSR 0x65C (PSys PL1/PL2) on boot unless -pmpnoauto is set.
    char arg[32];
    if (!PE_parse_boot_argn("-pmpnoauto", arg, sizeof(arg))) {
        int targetPl1 = kPsysDefaultPl1Watts;
        int targetPl2 = kPsysDefaultPl2Watts;
        int custom = 0;
        if (PE_parse_boot_argn("pmppsys", &custom, sizeof(custom)) &&
            custom >= kPsysPl1MinWatts && custom <= kPsysPl1MaxWatts) {
            targetPl1 = custom;
            targetPl2 = custom;
        }
        int e1 = applyPsysPl(false, targetPl1);
        int e2 = applyPsysPl(true, targetPl2);
        IOLog("PMProbe: auto PSys unlock PL1=%dW(err=%d) PL2=%dW(err=%d)\n",
              targetPl1, e1, targetPl2, e2);
    }

    registerService();
    IOLog("PMProbe: v1.1.0 started (mchc=%s)\n", gMchcDev ? "found" : "deferred");
    return true;
}

void PMProbe::stop(IOService *provider) {
    for (size_t i = sizeof(kChildOids) / sizeof(kChildOids[0]); i > 0; i--) {
        sysctl_unregister_oid(kChildOids[i - 1]);
    }
    sysctl_unregister_oid(&sysctl__debug_pmprobe);

    if (gLock) {
        IOLockLock(gLock);
        IOPCIDevice *dev = gMchcDev;
        gMchcDev = nullptr;
        IOLockUnlock(gLock);
        if (dev) {
            dev->release();
        }
        IOLockFree(gLock);
        gLock = nullptr;
    }

    super::stop(provider);
}
