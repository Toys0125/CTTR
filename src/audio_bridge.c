/* DirectSound's original IRQL guards assume a single guest CPU. Serialize
 * their protected sections with the hardware ISR on concurrent host threads. */
#include <windows.h>

extern void sub_00280990_gen(void);
extern void sub_002809B2_gen(void);
extern void sub_0028441A_gen(void);
static INIT_ONCE audio_once=INIT_ONCE_STATIC_INIT;
static CRITICAL_SECTION audio_lock;
static BOOL CALLBACK audio_init(PINIT_ONCE once,PVOID parameter,PVOID *context)
{
    (void)once;(void)parameter;(void)context;
    InitializeCriticalSection(&audio_lock);return TRUE;
}
static void audio_enter(void)
{
    InitOnceExecuteOnce(&audio_once,audio_init,NULL,NULL);
    EnterCriticalSection(&audio_lock);
}
void sub_00280990(void)
{
    audio_enter();sub_00280990_gen();
}
void sub_002809B2(void)
{
    sub_002809B2_gen();LeaveCriticalSection(&audio_lock);
}
void sub_0028441A(void)
{
    audio_enter();sub_0028441A_gen();LeaveCriticalSection(&audio_lock);
}
