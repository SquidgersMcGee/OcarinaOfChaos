/* (Survivors, 2026-12-04) The freeze watch. A run froze 7.5 minutes in with nothing in the log: no crash, the window open,
   no frame shown, and the vcores' lines said the game's threads were all waiting. A watch thread here sees no present for
   HOS_FREEZE_S seconds (10; 0: off) and writes, once a freeze: every thread's host stack ("FREEZE: beside it" lines,
   host/crash_threads.c), the kernel's waiters with the words they wait on and who holds the handles (hos_kernel_dump),
   and each game thread's last call out of the game's code with its frames (hos_thread_dump); then a line when frames come
   again. host/nn_vi.c tells it of each present. The lines first, flushed, then the dumps that take locks: a freeze that
   holds one of those still leaves the stacks in the log. */
#include "hos.h"
#include "crash_threads.h"

#include <stdlib.h>
#include <windows.h>

void hos_thread_dump(void);   /* (hos_thread.c) */
void hos_kernel_dump(void);   /* (hos_svc.c) */

static volatile LONG64 freeze_frames, freeze_last;   /* (the presents so far; the last one's hos_now_ns) */
static volatile LONG freeze_started;

static int64_t freeze_limit_ns(void) {
    const char *env = getenv("HOS_FREEZE_S");
    const int s = env && *env ? atoi(env) : 10;
    return s > 0 ? s * 1000000000LL : 0;
}

static DWORD WINAPI freeze_watch(void *unused) {
    (void)unused;
    const int64_t limit = freeze_limit_ns();
    int64_t reported = 0;   /* (the last present's time when this freeze was reported; 0: none reported) */
    for (;;) {
        Sleep(500);
        const int64_t last = InterlockedCompareExchange64(&freeze_last, 0, 0), now = hos_now_ns();
        if (reported && last != reported) {
            hos_log("FREEZE: frames again, %.1f s after the last before it (frame %lld)", (last - reported) * 1e-9,
                    (long long)InterlockedCompareExchange64(&freeze_frames, 0, 0));
            reported = 0;
        }
        if (reported || !last || now - last < limit) continue;
        reported = last;
        hos_log("FREEZE: no frame shown for %.1f s (frame %lld): every thread's stack, the kernel's waits and the game threads' "
                "last calls out follow", (now - last) * 1e-9, (long long)InterlockedCompareExchange64(&freeze_frames, 0, 0));
        hos_log_flush();
        hos_freeze_threads();
        hos_log_flush();
        hos_kernel_dump();
        hos_log_flush();
        hos_thread_dump();
        hos_log("FREEZE: the report is whole");
        hos_log_flush();
    }
    return 0;
}

void hos_freeze_present(int64_t frames) {
    InterlockedExchange64(&freeze_frames, frames);
    InterlockedExchange64(&freeze_last, hos_now_ns());
    if (freeze_started || InterlockedExchange(&freeze_started, 1)) return;
    if (!freeze_limit_ns()) {
        hos_log("freeze watch: off (HOS_FREEZE_S=0)");
        return;
    }
    HANDLE h = CreateThread(NULL, 0, freeze_watch, NULL, 0, NULL);
    if (h) CloseHandle(h);
    hos_log("freeze watch: %s: no frame for %lld s writes every thread's stack (FREEZE: lines)", h ? "on" : "NOT started",
            (long long)(freeze_limit_ns() / 1000000000LL));
}
