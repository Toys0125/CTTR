/* Pace the guest producer, not just the presentation thread: queued frames
 * must not let simulation run ahead of a user-selected cap. */
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include "recomp/gen/recomp_funcs.h"

extern void sub_0019CB00_gen(void);
extern int guest_cpu_suspend(void);
extern void guest_cpu_resume(int held);
static volatile LONG frame_limit = -1;
static RECOMP_TLS int previous_limit;
static RECOMP_TLS int64_t previous_frame;
static RECOMP_TLS HANDLE frame_timer;

void cttr_frame_pacing_configure(int fps)
{
    InterlockedExchange(&frame_limit, fps >= 0 && fps <= 1000 ? fps : 0);
}

static void pace_frame(void)
{
    LARGE_INTEGER now, frequency;
    int limit=(int)InterlockedCompareExchange(&frame_limit,0,0);
    if (limit<0) {
        const char *value=getenv("RECOMP_FRAME_RATE_LIMIT");
        int initial=value ? atoi(value) : 0;
        if (initial<0 || initial>1000) initial=0;
        InterlockedCompareExchange(&frame_limit,initial,-1);
        limit=(int)InterlockedCompareExchange(&frame_limit,0,0);
    }
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    if (!limit || limit!=previous_limit || !previous_frame) {
        previous_frame=now.QuadPart; previous_limit=limit;
        return;
    }
    int64_t deadline=previous_frame+frequency.QuadPart/limit;
    if (now.QuadPart<deadline) {
        int held=guest_cpu_suspend();
        if (!frame_timer) {
            frame_timer=CreateWaitableTimerExW(NULL,NULL,2,TIMER_ALL_ACCESS);
            if (!frame_timer) frame_timer=CreateWaitableTimerW(NULL,FALSE,NULL);
        }
        while (now.QuadPart<deadline && InterlockedCompareExchange(&frame_limit,0,0)==limit) {
            int64_t remaining=deadline-now.QuadPart;
            if (frame_timer && remaining>frequency.QuadPart/2000) {
                LARGE_INTEGER due;
                /* Wake slightly early; a short yield loop absorbs timer
                 * overshoot without accumulating a frame of drift. */
                due.QuadPart=-((remaining-frequency.QuadPart/2000)*10000000/frequency.QuadPart);
                if (SetWaitableTimer(frame_timer,&due,0,NULL,NULL,FALSE))
                    WaitForSingleObject(frame_timer,INFINITE);
                else Sleep(1);
            } else SwitchToThread();
            QueryPerformanceCounter(&now);
        }
        guest_cpu_resume(held);
        QueryPerformanceCounter(&now);
    }
    /* No catch-up burst after slow frames, loading, pause or a debugger. */
    previous_frame=now.QuadPart;
}

void sub_0019CB00(void)
{
    pace_frame();
    /* Common level scripts select VSYNC_ABOVE_30 (2), which waits for two
     * emulated vblanks in park mode. Keep its logical value/restore semantics
     * intact; only skip this console render wait. Native DXGI Present still
     * obeys the saved VSync setting, independently of the optional cap. */
    sub_0019CB00_gen();
}
