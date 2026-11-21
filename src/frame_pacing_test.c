#include "frame_pacing.c"
#include <stdio.h>

RECOMP_TLS uint32_t g_esp;
static int suspended, resumed, rendered;
int guest_cpu_suspend(void) { suspended++; return 1; }
void guest_cpu_resume(int held) { if (held) resumed++; }
void sub_0019CB00_gen(void) { rendered++; g_esp+=4; }
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#c); exit(1); } } while (0)

int main(void)
{
    LARGE_INTEGER begin,end,frequency;
    QueryPerformanceFrequency(&frequency);
    const int caps[]={30,60,144};
    for (unsigned cap=0;cap<3;cap++) {
        cttr_frame_pacing_configure(caps[cap]);
        pace_frame(); /* configuration reset */
        QueryPerformanceCounter(&begin);
        for (unsigned i=0;i<12;i++) sub_0019CB00();
        QueryPerformanceCounter(&end);
        double elapsed=(double)(end.QuadPart-begin.QuadPart)/frequency.QuadPart;
        CHECK(elapsed>=12.0/caps[cap]*0.98);
        CHECK(elapsed<12.0/caps[cap]+0.3);
        printf("cap %d: %.2f FPS\n",caps[cap],12.0/elapsed);
    }
    CHECK(g_esp==36*4 && rendered==36 && suspended==resumed && suspended==36);
    Sleep(80); /* Late frame is immediate, next frame still waits. */
    pace_frame(); CHECK(suspended==36);
    pace_frame(); CHECK(suspended==37 && resumed==37);
    cttr_frame_pacing_configure(0);
    for (int i=0;i<100;i++) pace_frame();
    CHECK(suspended==37 && previous_limit==0);
    cttr_frame_pacing_configure(1001); CHECK(frame_limit==0);
    if (frame_timer) CloseHandle(frame_timer);
    puts("frame pacing, uncapped mode, live changes, stalls and guest CPU yield passed");
    return 0;
}
