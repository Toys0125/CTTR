/* Poll host input at the verified XAPI boundary. Original handles and device
 * discovery remain valid; state reads no longer depend on USB TD rearming. */
#include "recomp/gen/recomp_funcs.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "usb_gamepad.h"
#include "ohci.h"

extern void sub_002B2B14_gen(void);
extern void sub_002B2AB2_gen(void);
extern void sub_002B2B08_gen(void);
static SRWLOCK input_lock=SRWLOCK_INIT;
static struct {uint32_t handle,port,packet;uint8_t report[18];} pads[8];

static int native_input(void)
{
    const char *setting=getenv("RECOMP_NATIVE_INPUT");
    return !setting||atoi(setting)!=0;
}

void sub_002B2AB2(void)
{
    uint32_t type=MEM32(g_esp+4),port=MEM32(g_esp+8);
    sub_002B2AB2_gen();
    if(native_input()&&type==0x002B1B54&&port<4&&g_eax) {
        AcquireSRWLockExclusive(&input_lock);
        int host_port=xbox_OhciHostPadForGuestPort(port);
        if(host_port<0 || host_port>=4) { ReleaseSRWLockExclusive(&input_lock); return; }
        for(unsigned i=0;i<8;i++)if(!pads[i].handle||pads[i].handle==g_eax) {
            memset(&pads[i],0,sizeof pads[i]);pads[i].handle=g_eax;pads[i].port=host_port;
            fprintf(stderr,"[INPUT] native host polling: guest port %u -> host %u, original handle %08X\n",port,host_port,g_eax);
            break;
        }
        ReleaseSRWLockExclusive(&input_lock);
    }
}

void sub_002B2B08(void)
{
    uint32_t handle=MEM32(g_esp+4);
    AcquireSRWLockExclusive(&input_lock);
    for(unsigned i=0;i<8;i++)if(pads[i].handle==handle)memset(&pads[i],0,sizeof pads[i]);
    ReleaseSRWLockExclusive(&input_lock);
    sub_002B2B08_gen();
}

static int read_host_state(uint32_t handle,uint32_t output)
{
    int handled=0;
    if(!native_input()||output<0x10000||output>0x04000000-22)return 0;
    AcquireSRWLockExclusive(&input_lock);
    for(unsigned i=0;i<8;i++)if(handle&&pads[i].handle==handle) {
        uint8_t report[20];
        if(usb_gamepad_report((int)pads[i].port,report,sizeof report)!=20)break;
        if(!pads[i].packet||memcmp(pads[i].report,report+2,18)) {
            pads[i].packet++;memcpy(pads[i].report,report+2,18);
        }
        MEM32(output)=pads[i].packet;
        memcpy((void *)(g_xbox_mem_offset+output+4),pads[i].report,18);
        g_eax=0;g_esp+=12;handled=1;break; /* XInputGetState: stdcall ret 8 */
    }
    ReleaseSRWLockExclusive(&input_lock);
    return handled;
}

void sub_002B2B14(void)
{
    uint32_t caller = MEM32(g_esp), handle = MEM32(g_esp + 4), output = MEM32(g_esp + 8);
    static int enabled = -1;
    static struct {
        uint32_t handle, status, buttons;
        uint8_t analog[8];
        DWORD next_report;
    } history[8];
    if (enabled < 0) enabled = getenv("RECOMP_INPUT_DIAG") != NULL;
    if(!read_host_state(handle,output))sub_002B2B14_gen();
    if (enabled) {
        unsigned slot;
        uint32_t packet = 0, buttons = 0;
        uint8_t analog[8] = {0};
        DWORD now = GetTickCount();
        if (g_eax == 0 && output >= 0x10000 && output < 0x03FFFFE8) {
            packet = MEM32(output);
            buttons = MEM16(output + 4);
            memcpy(analog, (const void *)(g_xbox_mem_offset + output + 6), 8);
        }
        for (slot = 0; slot < 7; slot++)
            if (!history[slot].handle || history[slot].handle == handle) break;
        if (history[slot].handle != handle || history[slot].status != g_eax ||
            history[slot].buttons != buttons || memcmp(history[slot].analog, analog, 8) ||
            (int32_t)(now - history[slot].next_report) >= 0) {
            fprintf(stderr, "[GUEST PAD] caller=%08X handle=%08X status=%08X packet=%u buttons=%04X analog=",
                    caller, handle, g_eax, packet, buttons);
            for (unsigned i = 0; i < 8; i++) fprintf(stderr, "%02X", analog[i]);
            fprintf(stderr, "\n");
            history[slot].handle = handle;
            history[slot].status = g_eax;
            history[slot].buttons = buttons;
            memcpy(history[slot].analog, analog, 8);
            history[slot].next_report = now + 5000;
        }
    }
}
