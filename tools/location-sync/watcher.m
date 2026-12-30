#import <Foundation/Foundation.h>
#import <IOKit/IOMessage.h>
#import <IOKit/IOKitLib.h>
#import <IOKit/pwr_mgt/IOPMLib.h>
#import <Network/Network.h>
#include <notify.h>
#include <spawn.h>
#include <sys/wait.h>

extern char **environ;

static NSString *gScriptPath = nil;
static dispatch_queue_t gQueue = nil;
static dispatch_source_t gDebounceTimer = nil;
static BOOL gRunning = NO;
static BOOL gPending = NO;
static io_connect_t gRootPort = IO_OBJECT_NULL;
static BOOL gWasDisplayOff = NO;
static BOOL gWasLocked = NO;
static BOOL gNetworkSatisfied = NO;
static nw_path_monitor_t gPathMonitor = nil;

static void runSync(NSString *reason, int waitNetwork) {
    if (gRunning) {
        gPending = YES;
        return;
    }
    gRunning = YES;
    gPending = NO;

    NSString *waitStr = [NSString stringWithFormat:@"%d", waitNetwork];
    NSLog(@"location-sync: triggering sync (reason=%@, wait=%@s)", reason, waitStr);

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        const char *argv[] = {
            "/usr/bin/python3",
            gScriptPath.fileSystemRepresentation,
            "auto",
            "--wait-network",
            waitStr.UTF8String,
            NULL
        };
        pid_t pid = 0;
        int rc = posix_spawn(&pid, "/usr/bin/python3", NULL, NULL, (char *const *)argv, environ);
        if (rc == 0) {
            int status = 0;
            waitpid(pid, &status, 0);
            if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
                NSLog(@"location-sync: sync exited with status=%d", status);
            }
        } else {
            NSLog(@"location-sync: posix_spawn failed rc=%d", rc);
        }

        dispatch_async(gQueue, ^{
            gRunning = NO;
            if (gPending) {
                gPending = NO;
                runSync(@"pending", 15);
            }
        });
    });
}

static void scheduleSync(NSString *reason, double delaySec, int waitNetwork) {
    dispatch_async(gQueue, ^{
        if (gDebounceTimer) {
            dispatch_source_cancel(gDebounceTimer);
            gDebounceTimer = nil;
        }
        gDebounceTimer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, gQueue);
        dispatch_source_set_timer(
            gDebounceTimer,
            dispatch_time(DISPATCH_TIME_NOW, (int64_t)(delaySec * NSEC_PER_SEC)),
            DISPATCH_TIME_FOREVER,
            (uint64_t)(0.5 * NSEC_PER_SEC)
        );
        dispatch_source_set_event_handler(gDebounceTimer, ^{
            if (gDebounceTimer) {
                dispatch_source_cancel(gDebounceTimer);
                gDebounceTimer = nil;
            }
            runSync(reason, waitNetwork);
        });
        dispatch_resume(gDebounceTimer);
    });
}

static void systemPowerCallback(void *refCon, io_service_t service, natural_t messageType, void *messageArgument) {
    (void)refCon;
    (void)service;
    switch (messageType) {
        case kIOMessageCanSystemSleep:
            IOAllowPowerChange(gRootPort, (long)messageArgument);
            break;
        case kIOMessageSystemWillSleep:
            gWasDisplayOff = YES;
            IOAllowPowerChange(gRootPort, (long)messageArgument);
            break;
        case kIOMessageSystemHasPoweredOn:
            gWasDisplayOff = NO;
            scheduleSync(@"system-wake", 6.0, 25);
            break;
        default:
            break;
    }
}

static void displayInterestCallback(void *refCon, io_service_t service, natural_t messageType, void *messageArgument) {
    (void)refCon;
    (void)service;
    (void)messageArgument;
    if (messageType == kIOMessageDeviceWillPowerOff) {
        gWasDisplayOff = YES;
    } else if (messageType == kIOMessageDeviceHasPoweredOn) {
        if (gWasDisplayOff) {
            gWasDisplayOff = NO;
            scheduleSync(@"display-wake", 5.0, 20);
        }
    }
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        if (argc < 2) {
            fprintf(stderr, "Usage: %s /path/to/location_sync.py\n", argv[0]);
            return 2;
        }
        gScriptPath = [NSString stringWithUTF8String:argv[1]];
        gQueue = dispatch_queue_create("com.redmibook.location-sync.watcher", DISPATCH_QUEUE_SERIAL);

        // 1. Listen for system sleep/wake (IOPMrootDomain)
        IONotificationPortRef pwrNotifyPort = NULL;
        io_object_t pwrNotifier = IO_OBJECT_NULL;
        gRootPort = IORegisterForSystemPower(NULL, &pwrNotifyPort, systemPowerCallback, &pwrNotifier);
        if (gRootPort != IO_OBJECT_NULL && pwrNotifyPort != NULL) {
            IONotificationPortSetDispatchQueue(pwrNotifyPort, gQueue);
        }

        // 2. Listen for display power off -> on (IODisplayWrangler, covers lid-pseudo-sleep & display sleep)
        IONotificationPortRef dispNotifyPort = IONotificationPortCreate(kIOMainPortDefault);
        if (dispNotifyPort != NULL) {
            IONotificationPortSetDispatchQueue(dispNotifyPort, gQueue);
            io_service_t wrangler = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceNameMatching("IODisplayWrangler"));
            if (wrangler != IO_OBJECT_NULL) {
                io_object_t dispNotifier = IO_OBJECT_NULL;
                IOServiceAddInterestNotification(dispNotifyPort, wrangler, kIOGeneralInterest, displayInterestCallback, NULL, &dispNotifier);
                IOObjectRelease(wrangler);
            }
        }

        // 3. Listen for screen unlock (locked -> unlocked)
        int lockToken = 0;
        if (notify_register_dispatch("com.apple.sessionagent.screenIsLocked", &lockToken, gQueue, ^(int token) {
            uint64_t state = 0;
            if (notify_get_state(token, &state) == NOTIFY_STATUS_OK) {
                BOOL locked = (state == 1);
                if (gWasLocked && !locked) {
                    scheduleSync(@"screen-unlock", 4.0, 20);
                }
                gWasLocked = locked;
            }
        }) == NOTIFY_STATUS_OK) {
            uint64_t state = 0;
            if (notify_get_state(lockToken, &state) == NOTIFY_STATUS_OK) {
                gWasLocked = (state == 1);
            }
        }

        // 4. Listen for network becoming reachable (e.g. HeliPort connects after boot or Wi-Fi/hotspot switch)
        gPathMonitor = nw_path_monitor_create();
        if (gPathMonitor != nil) {
            nw_path_monitor_set_queue(gPathMonitor, gQueue);
            nw_path_monitor_set_update_handler(gPathMonitor, ^(nw_path_t path) {
                BOOL satisfied = (nw_path_get_status(path) == nw_path_status_satisfied);
                if (satisfied && !gNetworkSatisfied) {
                    scheduleSync(@"network-up", 4.0, 20);
                }
                gNetworkSatisfied = satisfied;
            });
            nw_path_monitor_start(gPathMonitor);
        }

        // 5. Initial sync on daemon startup (boot)
        scheduleSync(@"boot", 3.0, 30);

        dispatch_main();
    }
    return 0;
}
