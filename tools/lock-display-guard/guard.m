#import <Foundation/Foundation.h>
#import <IOKit/pwr_mgt/IOPMLib.h>
#include <notify.h>
#include <unistd.h>

// loginwindow checks PreventUserIdleDisplaySleep before its lock UI timeout.
static void setLocked(BOOL locked) {
    static IOPMAssertionID assertion = kIOPMNullAssertionID;
    if (locked == (assertion != kIOPMNullAssertionID)) return;
    IOReturn status;
    if (locked) {
        status = IOPMAssertionCreateWithName(kIOPMAssertionTypePreventUserIdleDisplaySleep,
            kIOPMAssertionLevelOn, CFSTR("RedmiBook lock screen guard"), &assertion);
    } else {
        status = IOPMAssertionRelease(assertion);
        assertion = kIOPMNullAssertionID;
    }
    // launchd restarts us and we re-read the lock state.
    if (status != kIOReturnSuccess) exit(1);
}

int main(void) {
    @autoreleasepool {
        NSDistributedNotificationCenter *center = NSDistributedNotificationCenter.defaultCenter;
#ifdef GUARD_TEST
        NSString *prefix = @"com.redmibook.test.";
#else
        NSString *prefix = @"com.apple.";
#endif
        NSString *lock = [prefix stringByAppendingString:@"screenIsLocked"];
        NSString *unlock = [prefix stringByAppendingString:@"screenIsUnlocked"];
        NSString *uid = [NSString stringWithFormat:@"%u", getuid()];
        for (NSString *event in @[lock, unlock]) {
            [center addObserverForName:event object:nil queue:NSOperationQueue.mainQueue
                usingBlock:^(NSNotification *note) {
                    if (note.object && ![uid isEqual:[note.object description]]) return;
                    setLocked([note.name isEqual:lock]);
                }];
        }
#ifndef GUARD_TEST
        // Recover if launchd restarts the agent while the session is locked.
        int token;
        if (notify_register_check("com.apple.sessionagent.screenIsLocked", &token) == NOTIFY_STATUS_OK) {
            uint64_t state;
            if (notify_get_state(token, &state) == NOTIFY_STATUS_OK) setLocked(state == 1);
            notify_cancel(token);
        }
#endif
        [[NSRunLoop mainRunLoop] run];
    }
    return 0;
}
