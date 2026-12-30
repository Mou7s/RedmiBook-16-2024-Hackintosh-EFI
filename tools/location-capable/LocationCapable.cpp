//
//  LocationCapable.cpp
//  LocationCapable
//
//  Lilu plugin for Hackintosh (itlwm / no native CWInterface):
//  Hooks XNU's _cs_validate_page and _cs_validate_range via Lilu KernelPatcher
//  and patches /usr/libexec/locationd's _CLDaemonGetLocationServicesCapable
//  in-memory on page validation.
//
//  This makes locationd take the "guest devices are always considered location
//  services capable" branch and return YES, allowing Apple Maps (MapKit) and
//  CoreLocation clients to use location-sync coordinates without failing with
//  MKLocationErrorDomain Code=3 ("does not have Wi-Fi").
//

#include <Headers/kern_api.hpp>
#include <Headers/kern_patcher.hpp>
#include <Headers/kern_util.hpp>
#include <Headers/plugin_start.hpp>
#include <libkern/OSAtomic.h>

// macOS 26.7.3 (25G342) /usr/libexec/locationd (x86_64)
// _CLDaemonGetLocationServicesCapable @ 0x1005c6e43 (page offset 0x0e43):
//   e8 38 7f b4 ff          callq 0x10010ed80
//   e8 4f b9 b4 ff          callq 0x10011279c   ; MGCopyAnswer(@"IsVirtualDevice")
//   84 c0                   testb %al, %al
//   74 6e                   je    0x1005c6ebf   ; -> CLWifiService::syncgetIsAvailable
//   48 83 3d a7 b1 31 00 ff cmpq  $-1, ...
//
// Replacing `74 6e` (at page offset 0x0e4f) with `90 90` (nop; nop) unconditionally
// enters the return-YES path.
static constexpr size_t kPageOffset = 0x0e43;
static constexpr size_t kPatchRelOffset = 12; // offset of `74 6e` within kLocdFind

static const uint8_t kLocdFind[16] = {
    0xe8, 0x38, 0x7f, 0xb4, 0xff,
    0xe8, 0x4f, 0xb9, 0xb4, 0xff,
    0x84, 0xc0,
    0x74, 0x6e,
    0x48, 0x83,
};

// Little-endian first 8 bytes of kLocdFind for fast single-instruction page filter
static constexpr uint64_t kLocdHead64 = 0xb94fe8ffb47f38e8ULL;

static mach_vm_address_t orgCsValidatePage = 0;
static mach_vm_address_t orgCsValidateRange = 0;
static volatile SInt32 gPatchCount = 0;

static inline void patchLocationdPage(const uint8_t *page) {
    uint64_t head = 0;
    lilu_os_memcpy(&head, page + kPageOffset, sizeof(head));
    if (head != kLocdHead64) {
        return;
    }
    if (memcmp(page + kPageOffset, kLocdFind, sizeof(kLocdFind)) == 0) {
        if (MachInfo::setKernelWriting(true, KernelPatcher::kernelWriteLock) == KERN_SUCCESS) {
            uint8_t *target = const_cast<uint8_t *>(page + kPageOffset + kPatchRelOffset);
            target[0] = 0x90;
            target[1] = 0x90;
            MachInfo::setKernelWriting(false, KernelPatcher::kernelWriteLock);
            SInt32 n = OSIncrementAtomic(&gPatchCount) + 1;
            SYSLOG("loccap", "patched locationd _CLDaemonGetLocationServicesCapable (count=%d)", n);
        } else {
            SYSLOG("loccap", "failed to enable kernel writing for locationd patch");
        }
    }
}

// XNU 25 _cs_validate_page signature (7 args, void return):
// void cs_validate_page(vnode_t vp, memory_object_t pager,
//     memory_object_offset_t page_offset, const void *data,
//     int *validated_p, int *tainted_p, int *nx_p);
static void wrappedCsValidatePage(
    void *vp,
    memory_object_t pager,
    memory_object_offset_t page_offset,
    const void *data,
    int *validated_p,
    int *tainted_p,
    int *nx_p
) {
    FunctionCast(wrappedCsValidatePage, orgCsValidatePage)(
        vp, pager, page_offset, data, validated_p, tainted_p, nx_p
    );

    if (data != nullptr && validated_p != nullptr && *validated_p != 0) {
        patchLocationdPage(static_cast<const uint8_t *>(data));
    }
}

static boolean_t wrappedCsValidateRange(
    void *vp,
    memory_object_t pager,
    memory_object_offset_t offset,
    const void *data,
    vm_size_t size,
    unsigned *tainted
) {
    boolean_t res = FunctionCast(wrappedCsValidateRange, orgCsValidateRange)(
        vp, pager, offset, data, size, tainted
    );

    if (res && data != nullptr && size >= PAGE_SIZE) {
        const uint8_t *base = static_cast<const uint8_t *>(data);
        for (size_t off = 0; off + PAGE_SIZE <= size; off += PAGE_SIZE) {
            patchLocationdPage(base + off);
        }
    }

    return res;
}

static void onPatcherLoad(void *, KernelPatcher &patcher) {
    KernelPatcher::RouteRequest routes[] = {
        {"_cs_validate_page", wrappedCsValidatePage, orgCsValidatePage},
        {"_cs_validate_range", wrappedCsValidateRange, orgCsValidateRange},
    };
    if (!patcher.routeMultipleLong(KernelPatcher::KernelID, routes, arrsize(routes))) {
        SYSLOG("loccap", "failed to route cs_validate hooks (%d)", patcher.getError());
        patcher.clearError();
    } else {
        SYSLOG("loccap", "hooked _cs_validate_page and _cs_validate_range for locationd");
    }
}

static const char *bootargOff[] {
    "-loccapoff"
};

static const char *bootargDebug[] {
    "-loccapdbg"
};

static const char *bootargBeta[] {
    "-loccapbeta"
};

static void pluginStart() {
    auto err = lilu.onPatcherLoad(onPatcherLoad);
    if (err != LiluAPI::Error::NoError) {
        SYSLOG("loccap", "failed to register onPatcherLoad (%d)", err);
    }
}

PluginConfiguration ADDPR(config) {
    xStringify(PRODUCT_NAME),
    parseModuleVersion(xStringify(MODULE_VERSION)),
    LiluAPI::AllowNormal,
    bootargOff,
    arrsize(bootargOff),
    bootargDebug,
    arrsize(bootargDebug),
    bootargBeta,
    arrsize(bootargBeta),
    KernelVersion::Sonoma,
    KernelVersion::Tahoe,
    pluginStart,
};
