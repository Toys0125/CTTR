/* XAPI controller completion diagnostics. Report storage is 32 bytes at
 * object+0x32, followed by the URB at +0x52. Never copy a corrupt URB length
 * into the previous-state buffer. The original caller rearms the request. */
#include "recomp/gen/recomp_funcs.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void sub_002B36C0_gen(void);
extern void sub_002B86CE_gen(void);
static SRWLOCK history_lock=SRWLOCK_INIT;
static struct Completion {
    unsigned long long time;
    DWORD thread;
    uint32_t controller,td,urb_address;
    unsigned char descriptor[32],urb[48];
    int have_td,have_urb;
} history[32];
static unsigned long long sequence;
static unsigned incidents;

static int snapshot(uint32_t va,void *output,size_t size)
{
    if((uint64_t)va+size>UINT32_MAX) return 0;
    uintptr_t address=(uintptr_t)XBOX_PTR(va);
    MEMORY_BASIC_INFORMATION info;
    if(!VirtualQuery((void *)address,&info,sizeof info)||info.State!=MEM_COMMIT ||
       (info.Protect&(PAGE_NOACCESS|PAGE_GUARD)) ||
       address+size<(uintptr_t)address ||
       address+size>(uintptr_t)info.BaseAddress+info.RegionSize) return 0;
    memcpy(output,(void *)address,size);return 1;
}

static void hex_bytes(FILE *stream,const char *name,const unsigned char *bytes,size_t n,int valid)
{
    fprintf(stream,"%s=",name);
    if(!valid)fprintf(stream,"unavailable");
    else for(size_t i=0;i<n;i++)fprintf(stream,"%02X",bytes[i]);
    fputc('\n',stream);
}

static uint32_t read_word(const unsigned char *bytes)
{
    uint32_t value;
    memcpy(&value, bytes, sizeof value);
    return value;
}

static void fault_report(FILE *stream,uint32_t object,uint32_t length,int readable)
{
    unsigned char bytes[0xA4],stack[64];
    SYSTEMTIME time;GetLocalTime(&time);
    fprintf(stream,"[INPUT-REPORT-FAULT] %04u-%02u-%02u %02u:%02u:%02u.%03u thread=%lu "
        "object=%08X length=%08X readable=%d capacity=32 action=drop-report incident=%u\n",
        time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,time.wMilliseconds,
        GetCurrentThreadId(),object,length,readable,incidents);
    fprintf(stream,"eax=%08X ecx=%08X edx=%08X esp=%08X ebp=%08X ebx=%08X esi=%08X edi=%08X\n",
        g_eax,g_ecx,g_edx,g_esp,g_ebp,g_ebx,g_esi,g_edi);
    int valid=snapshot(object,bytes,sizeof bytes);
    hex_bytes(stream,"object_bytes",bytes,sizeof bytes,valid);
    valid=snapshot(g_esp,stack,sizeof stack);
    hex_bytes(stream,"guest_stack",stack,sizeof stack,valid);
    fprintf(stream,"USB completion history (oldest first), count=%llu\n",sequence<32?sequence:32);
    for(unsigned long long n=sequence>32?sequence-32:0;n<sequence;n++) {
        struct Completion *c=&history[n%32];
        fprintf(stream,"completion=%llu tick_ms=%llu thread=%lu controller=%08X td=%08X\n",
            n,c->time,c->thread,c->controller,c->td);
        if (c->have_td) {
            fprintf(stream,"td_cc=%u td_cbp=%08X td_be=%08X td_length=%u urb=%08X matches_report=%d\n",
                c->descriptor[3] >> 4,read_word(c->descriptor+4),
                read_word(c->descriptor+0xC),c->descriptor[0x1D],c->urb_address,
                readable && c->urb_address==object+0x52);
        }
        if (c->have_urb) {
            fprintf(stream,"urb_length_before=%08X urb_buffer=%08X\n",
                read_word(c->urb+0x14),read_word(c->urb+0x18));
        }
        hex_bytes(stream,"td_bytes",c->descriptor,sizeof c->descriptor,c->have_td);
        hex_bytes(stream,"urb_bytes",c->urb,sizeof c->urb,c->have_urb);
    }
    fflush(stream);
}

void sub_002B86CE(void)
{
    const char *enabled=getenv("RECOMP_INPUT_DIAGNOSTICS");
    if(enabled&&*enabled&&strcmp(enabled,"0")) {
        AcquireSRWLockExclusive(&history_lock);
        struct Completion *c=&history[sequence++%32];
        memset(c,0,sizeof *c);c->time=GetTickCount64();c->thread=GetCurrentThreadId();
        c->controller=g_ecx;c->td=g_edx;
        c->have_td=snapshot(c->td,c->descriptor,sizeof c->descriptor);
        if(c->have_td) {
            c->urb_address=read_word(c->descriptor+0x18);
            c->have_urb=snapshot(c->urb_address,c->urb,sizeof c->urb);
        }
        ReleaseSRWLockExclusive(&history_lock);
    }
    sub_002B86CE_gen();
}

void sub_002B36C0(void)
{
    uint32_t length=0;
    int readable=g_ecx<=UINT32_MAX-0x66 && snapshot(g_ecx+0x66,&length,sizeof length);
    if(readable&&length<=32) {sub_002B36C0_gen();return;}
    AcquireSRWLockExclusive(&history_lock);
    if(++incidents<=16) {
        const char *path=getenv("RECOMP_INPUT_FAULT_LOG");
        if(!path||!*path) {CreateDirectoryA("logs",NULL);path="logs/input-report-fault.log";}
        FILE *stream=fopen(path,"a");
        fault_report(stderr,g_ecx,length,readable);
        if(stream) {fault_report(stream,g_ecx,length,readable);fclose(stream);}
        else {fprintf(stderr,"[INPUT-REPORT-FAULT] could not open log: %s\n",path);fflush(stderr);}
    }
    ReleaseSRWLockExclusive(&history_lock);
    /* Do not copy or clamp malformed input. Preserve the previous state;
     * sub_002B357A restores the requested length before rearming the URB. */
    g_eax=0;g_esp+=4;
}
