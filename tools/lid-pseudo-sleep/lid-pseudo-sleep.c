/*
 * lid-pseudo-sleep: pure event-driven, zero-polling macOS daemon for S0ix/S0
 * machines (e.g. RedmiBook 16 2024 with SleepDisabled=1).
 *
 * When lid is closed AND running on battery power:
 *   saves current debug.hybridpm.epp and debug.hybridpm.pl1_w, then lowers them.
 * When lid opens, AC power is attached, or SIGTERM/SIGINT is received:
 *   restores the saved values.
 *
 * Zero polling, zero subprocesses, zero timers.
 * Links only against -framework IOKit -framework CoreFoundation.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IOMessage.h>
#include <IOKit/ps/IOPSKeys.h>
#include <IOKit/ps/IOPowerSources.h>
#include <IOKit/pwr_mgt/IOPM.h>

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

#define DEFAULT_CLOSED_EPP 220
#define DEFAULT_CLOSED_PL1_W 10
#define DEFAULT_STATE_PATH "/var/run/lid-pseudo-sleep.state"
#define LOG_MAX_BYTES (256 * 1024)

#define SYSCTL_EPP "debug.hybridpm.epp"
#define SYSCTL_PL1_W "debug.hybridpm.pl1_w"

static int g_sig_pipe[2] = { -1, -1 };
static volatile sig_atomic_t g_last_signal = 0;

typedef enum {
    POWER_UNKNOWN = 0,
    POWER_AC,
    POWER_BATTERY,
    POWER_UPS,
} power_source_t;

typedef struct {
    bool active;
    bool has_epp;
    bool has_pl1;
    int64_t epp;
    int64_t pl1_w;
} saved_state_t;

typedef struct {
    int target_epp;
    int target_pl1_w;
    bool dry_run;
    const char *state_path;
    const char *log_path;
    FILE *log_fp;

    io_service_t pm_root;
    IONotificationPortRef notify_port;
    io_object_t lid_notifier;
    CFRunLoopSourceRef io_source;
    CFRunLoopSourceRef ps_source;
    CFFileDescriptorRef sig_fdref;
    CFRunLoopSourceRef sig_source;

    saved_state_t saved;
    int last_lid_closed;      /* -1 unknown, 0 open, 1 closed */
    power_source_t last_pwr;
    bool initialized;
} daemon_ctx_t;

static const char *power_source_name(power_source_t p) {
    switch (p) {
    case POWER_AC:
        return "AC Power";
    case POWER_BATTERY:
        return "Battery Power";
    case POWER_UPS:
        return "UPS Power";
    default:
        return "Unknown";
    }
}

static void rotate_log_if_needed(daemon_ctx_t *ctx) {
    if (!ctx->log_path) {
        return;
    }
    struct stat st;
    if (stat(ctx->log_path, &st) != 0 || st.st_size < LOG_MAX_BYTES) {
        return;
    }
    if (ctx->log_fp) {
        fclose(ctx->log_fp);
        ctx->log_fp = NULL;
    }
    char backup[PATH_MAX];
    int n = snprintf(backup, sizeof(backup), "%s.1", ctx->log_path);
    if (n > 0 && (size_t)n < sizeof(backup)) {
        (void)rename(ctx->log_path, backup);
    }
    ctx->log_fp = fopen(ctx->log_path, "a");
}

static void log_msg(daemon_ctx_t *ctx, const char *fmt, ...) {
    char ts[32];
    time_t now = time(NULL);
    struct tm tm_buf;
    if (localtime_r(&now, &tm_buf) != NULL) {
        strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%S%z", &tm_buf);
    } else {
        snprintf(ts, sizeof(ts), "unknown-time");
    }

    FILE *out = stdout;
    if (ctx->log_path) {
        rotate_log_if_needed(ctx);
        if (!ctx->log_fp) {
            ctx->log_fp = fopen(ctx->log_path, "a");
        }
        if (ctx->log_fp) {
            out = ctx->log_fp;
        }
    }

    fprintf(out, "%s ", ts);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(out, fmt, ap);
    va_end(ap);
    fputc('\n', out);
    fflush(out);
}

static bool sysctl_get_int(const char *name, int64_t *out_val, size_t *out_len) {
    size_t len = 0;
    if (sysctlbyname(name, NULL, &len, NULL, 0) != 0) {
        return false;
    }
    if (out_len) {
        *out_len = len;
    }
    if (len == sizeof(int32_t)) {
        int32_t v = 0;
        if (sysctlbyname(name, &v, &len, NULL, 0) != 0) {
            return false;
        }
        if (out_val) {
            *out_val = v;
        }
        return true;
    }
    if (len == sizeof(int64_t)) {
        int64_t v = 0;
        if (sysctlbyname(name, &v, &len, NULL, 0) != 0) {
            return false;
        }
        if (out_val) {
            *out_val = v;
        }
        return true;
    }
    return false;
}

static bool sysctl_set_int(const char *name, int64_t val) {
    size_t len = 0;
    if (sysctlbyname(name, NULL, &len, NULL, 0) != 0) {
        return false;
    }
    if (len == sizeof(int32_t)) {
        int32_t v = (int32_t)val;
        return sysctlbyname(name, NULL, NULL, &v, sizeof(v)) == 0;
    }
    if (len == sizeof(int64_t)) {
        int64_t v = val;
        return sysctlbyname(name, NULL, NULL, &v, sizeof(v)) == 0;
    }
    errno = EINVAL;
    return false;
}

static int read_lid_closed(io_service_t pm_root) {
    if (pm_root == IO_OBJECT_NULL) {
        return -1;
    }
    CFTypeRef prop = IORegistryEntryCreateCFProperty(
        pm_root, CFSTR("AppleClamshellState"), kCFAllocatorDefault, 0);
    if (!prop) {
        return -1;
    }
    int result = -1;
    if (CFGetTypeID(prop) == CFBooleanGetTypeID()) {
        result = CFBooleanGetValue((CFBooleanRef)prop) ? 1 : 0;
    }
    CFRelease(prop);
    return result;
}

static power_source_t read_power_source(void) {
    CFTypeRef info = IOPSCopyPowerSourcesInfo();
    if (!info) {
        return POWER_UNKNOWN;
    }
    power_source_t result = POWER_UNKNOWN;
    CFStringRef type = IOPSGetProvidingPowerSourceType(info);
    if (type) {
        if (CFEqual(type, CFSTR(kIOPSACPowerValue))) {
            result = POWER_AC;
        } else if (CFEqual(type, CFSTR(kIOPSBatteryPowerValue))) {
            result = POWER_BATTERY;
        } else if (CFEqual(type, CFSTR("UPS Power"))) {
            result = POWER_UPS;
        }
    }
    CFRelease(info);
    return result;
}

static bool load_state_file(const char *path, saved_state_t *state) {
    memset(state, 0, sizeof(*state));
    FILE *fp = fopen(path, "r");
    if (!fp) {
        return false;
    }
    char line[128];
    while (fgets(line, sizeof(line), fp) != NULL) {
        char *end = NULL;
        if (strncmp(line, "epp=", 4) == 0) {
            errno = 0;
            long long v = strtoll(line + 4, &end, 10);
            if (errno == 0 && end != line + 4) {
                state->epp = (int64_t)v;
                state->has_epp = true;
            }
        } else if (strncmp(line, "pl1_w=", 6) == 0) {
            errno = 0;
            long long v = strtoll(line + 6, &end, 10);
            if (errno == 0 && end != line + 6) {
                state->pl1_w = (int64_t)v;
                state->has_pl1 = true;
            }
        }
    }
    fclose(fp);
    if (state->has_epp || state->has_pl1) {
        state->active = true;
        return true;
    }
    return false;
}

static bool save_state_file(const char *path, const saved_state_t *state) {
    char tmp[PATH_MAX];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp.%ld", path, (long)getpid());
    if (n <= 0 || (size_t)n >= sizeof(tmp)) {
        return false;
    }
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        return false;
    }
    FILE *fp = fdopen(fd, "w");
    if (!fp) {
        close(fd);
        unlink(tmp);
        return false;
    }
    if (state->has_epp) {
        fprintf(fp, "epp=%" PRId64 "\n", state->epp);
    }
    if (state->has_pl1) {
        fprintf(fp, "pl1_w=%" PRId64 "\n", state->pl1_w);
    }
    bool ok = (fflush(fp) == 0);
    if (fclose(fp) != 0) {
        ok = false;
    }
    if (!ok || rename(tmp, path) != 0) {
        unlink(tmp);
        return false;
    }
    return true;
}

static void remove_state_file(const char *path) {
    if (unlink(path) != 0 && errno != ENOENT) {
        /* ignore cleanup errors */
    }
}

static void apply_power_save(daemon_ctx_t *ctx) {
    if (!ctx->saved.active) {
        saved_state_t s = { 0 };
        s.has_epp = sysctl_get_int(SYSCTL_EPP, &s.epp, NULL);
        s.has_pl1 = sysctl_get_int(SYSCTL_PL1_W, &s.pl1_w, NULL);
        s.active = true;
        ctx->saved = s;

        if (!ctx->dry_run) {
            if (!save_state_file(ctx->state_path, &ctx->saved)) {
                log_msg(ctx, "WARN: failed to save state file %s: %s",
                        ctx->state_path, strerror(errno));
            }
        }
        log_msg(ctx,
                "ENTER low-power (saved epp=%s%" PRId64 " pl1_w=%s%" PRId64
                " -> target epp=%d pl1_w=%d%s)",
                s.has_epp ? "" : "n/a(", s.has_epp ? s.epp : 0,
                s.has_pl1 ? "" : "n/a(", s.has_pl1 ? s.pl1_w : 0,
                ctx->target_epp, ctx->target_pl1_w,
                ctx->dry_run ? ", dry-run" : "");
    }

    if (ctx->dry_run) {
        return;
    }

    if (ctx->saved.has_epp) {
        if (!sysctl_set_int(SYSCTL_EPP, ctx->target_epp)) {
            log_msg(ctx, "ERROR: sysctlbyname(%s=%d) failed: %s",
                    SYSCTL_EPP, ctx->target_epp, strerror(errno));
        }
    }
    if (ctx->saved.has_pl1) {
        if (!sysctl_set_int(SYSCTL_PL1_W, ctx->target_pl1_w)) {
            log_msg(ctx, "ERROR: sysctlbyname(%s=%d) failed: %s",
                    SYSCTL_PL1_W, ctx->target_pl1_w, strerror(errno));
        }
    }
}

static void restore_power_state(daemon_ctx_t *ctx, const char *reason) {
    if (!ctx->saved.active) {
        return;
    }

    log_msg(ctx,
            "RESTORE (%s): epp=%" PRId64 " pl1_w=%" PRId64 "%s",
            reason,
            ctx->saved.has_epp ? ctx->saved.epp : -1,
            ctx->saved.has_pl1 ? ctx->saved.pl1_w : -1,
            ctx->dry_run ? " (dry-run)" : "");

    if (!ctx->dry_run) {
        bool ok = true;
        if (ctx->saved.has_epp && !sysctl_set_int(SYSCTL_EPP, ctx->saved.epp)) {
            log_msg(ctx, "ERROR: restore %s=%" PRId64 " failed: %s",
                    SYSCTL_EPP, ctx->saved.epp, strerror(errno));
            ok = false;
        }
        if (ctx->saved.has_pl1 && !sysctl_set_int(SYSCTL_PL1_W, ctx->saved.pl1_w)) {
            log_msg(ctx, "ERROR: restore %s=%" PRId64 " failed: %s",
                    SYSCTL_PL1_W, ctx->saved.pl1_w, strerror(errno));
            ok = false;
        }
        if (ok) {
            remove_state_file(ctx->state_path);
        }
    }

    memset(&ctx->saved, 0, sizeof(ctx->saved));
}

static void evaluate_state(daemon_ctx_t *ctx, const char *trigger) {
    int lid_closed = read_lid_closed(ctx->pm_root);
    power_source_t pwr = read_power_source();

    bool changed = !ctx->initialized ||
                   lid_closed != ctx->last_lid_closed ||
                   pwr != ctx->last_pwr;
    if (!changed) {
        return;
    }

    ctx->initialized = true;
    ctx->last_lid_closed = lid_closed;
    ctx->last_pwr = pwr;

    log_msg(ctx, "EVENT [%s]: lid=%s power=%s",
            trigger,
            lid_closed == 1 ? "closed" : (lid_closed == 0 ? "open" : "unknown"),
            power_source_name(pwr));

    if (lid_closed == 1 && pwr == POWER_BATTERY) {
        apply_power_save(ctx);
    } else if (lid_closed == 0 || pwr == POWER_AC) {
        restore_power_state(ctx, lid_closed == 0 ? "lid opened" : "AC power");
    }
}

static void lid_interest_callback(void *refcon, io_service_t service,
                                  uint32_t message_type, void *message_arg) {
    (void)service;
    (void)message_arg;
    daemon_ctx_t *ctx = (daemon_ctx_t *)refcon;
    const char *msg = "io-interest";
    if (message_type == kIOPMMessageClamshellStateChange) {
        msg = "clamshell-change";
    }
    evaluate_state(ctx, msg);
}

static void power_source_callback(void *refcon) {
    daemon_ctx_t *ctx = (daemon_ctx_t *)refcon;
    evaluate_state(ctx, "power-source-change");
}

static void signal_handler(int sig) {
    g_last_signal = sig;
    uint8_t byte = (uint8_t)sig;
    if (g_sig_pipe[1] >= 0) {
        ssize_t r = write(g_sig_pipe[1], &byte, 1);
        (void)r;
    }
}

static void signal_fd_callback(CFFileDescriptorRef fdref,
                               CFOptionFlags callBackTypes, void *info) {
    (void)fdref;
    (void)callBackTypes;
    daemon_ctx_t *ctx = (daemon_ctx_t *)info;

    uint8_t buf[32];
    ssize_t n;
    while ((n = read(g_sig_pipe[0], buf, sizeof(buf))) > 0) {
        /* drain pipe */
    }

    int sig = (int)g_last_signal;
    log_msg(ctx, "SIGNAL %d received, shutting down", sig);
    restore_power_state(ctx, "signal exit");
    CFRunLoopStop(CFRunLoopGetCurrent());
}

static bool setup_signals(daemon_ctx_t *ctx) {
    if (pipe(g_sig_pipe) != 0) {
        return false;
    }
    int flags = fcntl(g_sig_pipe[0], F_GETFL, 0);
    fcntl(g_sig_pipe[0], F_SETFL, flags | O_NONBLOCK);
    flags = fcntl(g_sig_pipe[1], F_GETFL, 0);
    fcntl(g_sig_pipe[1], F_SETFL, flags | O_NONBLOCK);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    if (sigaction(SIGTERM, &sa, NULL) != 0 ||
        sigaction(SIGINT, &sa, NULL) != 0) {
        return false;
    }

    CFFileDescriptorContext fdctx = { 0, ctx, NULL, NULL, NULL };
    ctx->sig_fdref = CFFileDescriptorCreate(kCFAllocatorDefault, g_sig_pipe[0],
                                            false, signal_fd_callback, &fdctx);
    if (!ctx->sig_fdref) {
        return false;
    }
    CFFileDescriptorEnableCallBacks(ctx->sig_fdref,
                                      kCFFileDescriptorReadCallBack);
    ctx->sig_source = CFFileDescriptorCreateRunLoopSource(kCFAllocatorDefault,
                                                          ctx->sig_fdref, 0);
    if (!ctx->sig_source) {
        return false;
    }
    CFRunLoopAddSource(CFRunLoopGetCurrent(), ctx->sig_source,
                       kCFRunLoopDefaultMode);
    return true;
}

static void cleanup_ctx(daemon_ctx_t *ctx) {
    CFRunLoopRef rl = CFRunLoopGetCurrent();
    if (ctx->sig_source) {
        CFRunLoopRemoveSource(rl, ctx->sig_source, kCFRunLoopDefaultMode);
        CFRelease(ctx->sig_source);
        ctx->sig_source = NULL;
    }
    if (ctx->sig_fdref) {
        CFFileDescriptorInvalidate(ctx->sig_fdref);
        CFRelease(ctx->sig_fdref);
        ctx->sig_fdref = NULL;
    }
    if (ctx->ps_source) {
        CFRunLoopRemoveSource(rl, ctx->ps_source, kCFRunLoopDefaultMode);
        CFRelease(ctx->ps_source);
        ctx->ps_source = NULL;
    }
    if (ctx->lid_notifier != IO_OBJECT_NULL) {
        IOObjectRelease(ctx->lid_notifier);
        ctx->lid_notifier = IO_OBJECT_NULL;
    }
    if (ctx->io_source) {
        CFRunLoopRemoveSource(rl, ctx->io_source, kCFRunLoopDefaultMode);
        ctx->io_source = NULL;
    }
    if (ctx->notify_port) {
        IONotificationPortDestroy(ctx->notify_port);
        ctx->notify_port = NULL;
    }
    if (ctx->pm_root != IO_OBJECT_NULL) {
        IOObjectRelease(ctx->pm_root);
        ctx->pm_root = IO_OBJECT_NULL;
    }
    if (g_sig_pipe[0] >= 0) {
        close(g_sig_pipe[0]);
        g_sig_pipe[0] = -1;
    }
    if (g_sig_pipe[1] >= 0) {
        close(g_sig_pipe[1]);
        g_sig_pipe[1] = -1;
    }
    if (ctx->log_fp) {
        fclose(ctx->log_fp);
        ctx->log_fp = NULL;
    }
}

static int print_status(const char *state_path) {
    io_service_t pm_root = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("IOPMrootDomain"));
    int lid_closed = read_lid_closed(pm_root);
    if (pm_root != IO_OBJECT_NULL) {
        IOObjectRelease(pm_root);
    }

    power_source_t pwr = read_power_source();

    int64_t epp = 0, pl1 = 0;
    size_t epp_len = 0, pl1_len = 0;
    bool has_epp = sysctl_get_int(SYSCTL_EPP, &epp, &epp_len);
    bool has_pl1 = sysctl_get_int(SYSCTL_PL1_W, &pl1, &pl1_len);

    printf("AppleClamshellState : %s\n",
           lid_closed == 1 ? "Yes (closed)" : (lid_closed == 0 ? "No (open)" : "Unknown"));
    printf("PowerSource         : %s\n", power_source_name(pwr));
    if (has_epp) {
        printf("%-19s : %" PRId64 " (%zu-byte)\n", SYSCTL_EPP, epp, epp_len);
    } else {
        printf("%-19s : unavailable\n", SYSCTL_EPP);
    }
    if (has_pl1) {
        printf("%-19s : %" PRId64 " (%zu-byte)\n", SYSCTL_PL1_W, pl1, pl1_len);
    } else {
        printf("%-19s : unavailable\n", SYSCTL_PL1_W);
    }

    saved_state_t saved;
    if (load_state_file(state_path, &saved)) {
        printf("SavedState (%s):\n", state_path);
        if (saved.has_epp) {
            printf("  epp               : %" PRId64 "\n", saved.epp);
        }
        if (saved.has_pl1) {
            printf("  pl1_w             : %" PRId64 "\n", saved.pl1_w);
        }
    } else {
        printf("SavedState          : none (%s)\n", state_path);
    }
    return 0;
}

static bool parse_int_arg(const char *s, int min_v, int max_v, int *out) {
    char *end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < min_v || v > max_v) {
        return false;
    }
    *out = (int)v;
    return true;
}

static void print_usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s [options]\n"
            "  --status         Print current lid, power, epp, pl1_w, and saved state\n"
            "  --dry-run        Run event loop and log transitions without setting sysctl\n"
            "  --restore        Restore saved epp/pl1_w from state file and exit\n"
            "  --epp <0-255>    Target debug.hybridpm.epp on closed+battery (default: %d)\n"
            "  --pl1 <5-100>    Target debug.hybridpm.pl1_w on closed+battery (default: %d)\n"
            "  --state <path>   State file path (default: %s)\n"
            "  --log <path>     Optional bounded log file (rotates at 256 KiB)\n"
            "  -h, --help       Show this help\n",
            prog, DEFAULT_CLOSED_EPP, DEFAULT_CLOSED_PL1_W, DEFAULT_STATE_PATH);
}

int main(int argc, char **argv) {
    daemon_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.target_epp = DEFAULT_CLOSED_EPP;
    ctx.target_pl1_w = DEFAULT_CLOSED_PL1_W;
    ctx.state_path = DEFAULT_STATE_PATH;
    ctx.last_lid_closed = -1;
    ctx.last_pwr = POWER_UNKNOWN;

    bool mode_status = false;
    bool mode_restore = false;

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (strcmp(arg, "--status") == 0) {
            mode_status = true;
        } else if (strcmp(arg, "--dry-run") == 0) {
            ctx.dry_run = true;
        } else if (strcmp(arg, "--restore") == 0) {
            mode_restore = true;
        } else if (strcmp(arg, "--epp") == 0 && i + 1 < argc) {
            if (!parse_int_arg(argv[++i], 0, 255, &ctx.target_epp)) {
                fprintf(stderr, "Invalid --epp value (expected 0-255)\n");
                return 2;
            }
        } else if (strcmp(arg, "--pl1") == 0 && i + 1 < argc) {
            if (!parse_int_arg(argv[++i], 5, 100, &ctx.target_pl1_w)) {
                fprintf(stderr, "Invalid --pl1 value (expected 5-100)\n");
                return 2;
            }
        } else if (strcmp(arg, "--state") == 0 && i + 1 < argc) {
            ctx.state_path = argv[++i];
        } else if (strcmp(arg, "--log") == 0 && i + 1 < argc) {
            ctx.log_path = argv[++i];
        } else if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "Unknown argument: %s\n", arg);
            print_usage(argv[0]);
            return 2;
        }
    }

    if (mode_status) {
        return print_status(ctx.state_path);
    }

    if (mode_restore) {
        if (load_state_file(ctx.state_path, &ctx.saved)) {
            restore_power_state(&ctx, "--restore");
        } else {
            log_msg(&ctx, "No saved state at %s", ctx.state_path);
        }
        cleanup_ctx(&ctx);
        return 0;
    }

    ctx.pm_root = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("IOPMrootDomain"));
    if (ctx.pm_root == IO_OBJECT_NULL) {
        log_msg(&ctx, "ERROR: IOPMrootDomain service not found");
        cleanup_ctx(&ctx);
        return 1;
    }

    ctx.notify_port = IONotificationPortCreate(kIOMainPortDefault);
    if (!ctx.notify_port) {
        log_msg(&ctx, "ERROR: IONotificationPortCreate failed");
        cleanup_ctx(&ctx);
        return 1;
    }

    ctx.io_source = IONotificationPortGetRunLoopSource(ctx.notify_port);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), ctx.io_source,
                       kCFRunLoopDefaultMode);

    kern_return_t kr = IOServiceAddInterestNotification(
        ctx.notify_port, ctx.pm_root, kIOGeneralInterest,
        lid_interest_callback, &ctx, &ctx.lid_notifier);
    if (kr != KERN_SUCCESS) {
        log_msg(&ctx, "ERROR: IOServiceAddInterestNotification failed: 0x%x", kr);
        cleanup_ctx(&ctx);
        return 1;
    }

    ctx.ps_source = IOPSNotificationCreateRunLoopSource(power_source_callback,
                                                        &ctx);
    if (!ctx.ps_source) {
        log_msg(&ctx, "ERROR: IOPSNotificationCreateRunLoopSource failed");
        cleanup_ctx(&ctx);
        return 1;
    }
    CFRunLoopAddSource(CFRunLoopGetCurrent(), ctx.ps_source,
                       kCFRunLoopDefaultMode);

    if (!setup_signals(&ctx)) {
        log_msg(&ctx, "ERROR: failed to setup signal handlers: %s",
                strerror(errno));
        cleanup_ctx(&ctx);
        return 1;
    }

    /* Recover any stale state file left behind by an unclean exit. */
    if (!ctx.dry_run && load_state_file(ctx.state_path, &ctx.saved)) {
        log_msg(&ctx, "Recovered stale saved state from %s (epp=%" PRId64 " pl1_w=%" PRId64 ")",
                ctx.state_path,
                ctx.saved.has_epp ? ctx.saved.epp : -1,
                ctx.saved.has_pl1 ? ctx.saved.pl1_w : -1);
    }

    log_msg(&ctx,
            "START pid=%ld epp=%d pl1_w=%d state=%s%s (event-driven, 0 polling)",
            (long)getpid(), ctx.target_epp, ctx.target_pl1_w,
            ctx.state_path, ctx.dry_run ? " [dry-run]" : "");

    /* Evaluate initial state once, then sleep in CFRunLoopRun(). */
    evaluate_state(&ctx, "startup");

    CFRunLoopRun();

    log_msg(&ctx, "EXIT clean");
    cleanup_ctx(&ctx);
    return 0;
}
