/* ISR exclusion, nested driver guards and concurrent voice-state updates. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
extern void sub_00280990(void),sub_002809B2(void),sub_0028441A(void);
static HANDLE attempting,inside;
static volatile unsigned counter;
#define CHECK(c) do{if(!(c)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c);exit(1);}}while(0)
void sub_00280990_gen(void){}
void sub_002809B2_gen(void){}
void sub_0028441A_gen(void)
{
    sub_00280990();SetEvent(inside);sub_002809B2(); /* ISR nests the same guard. */
}
static DWORD WINAPI interrupt_thread(void *unused)
{
    (void)unused;SetEvent(attempting);sub_0028441A();return 0;
}
static DWORD WINAPI writer_thread(void *unused)
{
    (void)unused;
    for(unsigned i=0;i<1000;i++) {
        sub_00280990();unsigned value=counter;
        if(!(i&15))SwitchToThread();
        counter=value+1;sub_002809B2();
    }
    return 0;
}
int main(void)
{
    attempting=CreateEventW(NULL,FALSE,FALSE,NULL);inside=CreateEventW(NULL,FALSE,FALSE,NULL);
    CHECK(attempting&&inside);
    sub_00280990();
    HANDLE irq=CreateThread(NULL,0,interrupt_thread,NULL,0,NULL);CHECK(irq);
    CHECK(WaitForSingleObject(attempting,2000)==WAIT_OBJECT_0);
    CHECK(WaitForSingleObject(inside,30)==WAIT_TIMEOUT);
    sub_002809B2();
    CHECK(WaitForSingleObject(inside,2000)==WAIT_OBJECT_0);
    CHECK(WaitForSingleObject(irq,2000)==WAIT_OBJECT_0);CloseHandle(irq);
    HANDLE writers[2]={CreateThread(NULL,0,writer_thread,NULL,0,NULL),CreateThread(NULL,0,writer_thread,NULL,0,NULL)};
    CHECK(writers[0]&&writers[1]);
    CHECK(WaitForMultipleObjects(2,writers,TRUE,5000)==WAIT_OBJECT_0);
    CHECK(counter==2000);
    CloseHandle(writers[0]);CloseHandle(writers[1]);CloseHandle(attempting);CloseHandle(inside);
    puts("Audio synchronization: ISR exclusion, recursive guards and concurrent voice-state updates passed");return 0;
}
