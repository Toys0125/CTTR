/* Verify native controller polling at the original XAPI ABI boundary. */
#include "recomp/gen/recomp_funcs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "ohci.h"

RECOMP_TLS uint32_t g_eax,g_esp;
ptrdiff_t g_xbox_mem_offset;
static uint8_t reports[4][20];
#define report reports[0]
static unsigned original_reads,polled_port;
static unsigned first_port;
static uint32_t opened_handle=0x123400;
extern void sub_002B2AB2(void);
extern void sub_002B2B08(void);
#define CHECK(c) do{if(!(c)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c);exit(1);}}while(0)
void sub_002B2AB2_gen(void){g_eax=opened_handle;g_esp+=20;}
void sub_002B2B08_gen(void){g_esp+=8;}
void sub_002B2B14_gen(void){original_reads++;g_eax=1167;g_esp+=12;}
int usb_gamepad_report(int port,uint8_t *out,int max)
{CHECK(max>=20 && port>=0 && port<4);polled_port=port;memcpy(out,reports[port],20);return 20;}
int xbox_OhciHostPadForGuestPort(unsigned port)
{return xbox_OhciMapGuestPort(port,0,4,first_port,4);}
static void state(uint32_t handle)
{g_esp=0x2000;MEM32(g_esp)=0x12345;MEM32(g_esp+4)=handle;MEM32(g_esp+8)=0x10000;sub_002B2B14();CHECK(g_esp==0x200c);}
static void open_pad(uint32_t port,uint32_t handle)
{opened_handle=handle;g_esp=0x2000;MEM32(g_esp+4)=0x2B1B54;MEM32(g_esp+8)=port;sub_002B2AB2();CHECK(g_eax==handle&&g_esp==0x2014);}
int main(void)
{
    void *memory=calloc(1,0x20000);CHECK(memory);g_xbox_mem_offset=(ptrdiff_t)memory;
    _putenv_s("RECOMP_NATIVE_INPUT","1");
    open_pad(2,0x123400);
    report[1]=20;report[2]=0x10;report[4]=255;
    int16_t axis=-23456;memcpy(report+12,&axis,2);
    memset((void *)(g_xbox_mem_offset+0x10000),0xA5,24);
    state(0x123400);CHECK(!original_reads&&g_eax==0&&polled_port==0);
    CHECK(MEM32(0x10000)==1&&MEM16(0x10004)==0x10&&MEM8(0x10006)==255);
    CHECK((int16_t)MEM16(0x1000e)==axis&&MEM8(0x10016)==0xA5&&MEM8(0x10017)==0xA5);
    state(0x123400);CHECK(MEM32(0x10000)==1); /* unchanged packet */
    report[2]=0;report[4]=0;state(0x123400);CHECK(MEM32(0x10000)==2&&MEM16(0x10004)==0);
    _putenv_s("RECOMP_NATIVE_INPUT","0");state(0x123400);CHECK(original_reads==1&&g_eax==1167);
    _putenv_s("RECOMP_NATIVE_INPUT","1");
    g_esp=0x2000;MEM32(g_esp+4)=0x123400;sub_002B2B08();CHECK(g_esp==0x2008);
    state(0x123400);CHECK(original_reads==2); /* closed handle falls back */
    state(0x777);CHECK(original_reads==3);
    open_pad(0,0x123500);state(0x123500);CHECK(g_eax==0&&polled_port==2&&MEM32(0x10000)==1);
    open_pad(2,0x123480);state(0x123480);CHECK(g_eax==0&&polled_port==0&&MEM32(0x10000)==1);
    report[2]=0x10;state(0x123480);CHECK(MEM32(0x10000)==2);
    report[2]=0;state(0x123500);CHECK(MEM32(0x10000)==1); /* independent packet history */
    /* Four distinct reports and deliberately scrambled handle-open order.
     * Discovery order must never decide which player's controls are read. */
    first_port=2; /* Native PC default: guest 0..3 == host 0..3. */
    const unsigned ports[]={3,1,2,0};
    const unsigned hosts[]={3,1,2,0};
    for(unsigned i=0;i<4;i++) {
        memset(reports[i],0,20); reports[i][1]=20;
        reports[i][2]=(uint8_t)(1u<<i); reports[i][4+i]=255;
        int16_t axes[4]={(int16_t)(1000+i*3000),(int16_t)(-2000-i*2000),(int16_t)(7000+i*1000),(int16_t)(-8000-i*1000)};
        memcpy(reports[i]+12,axes,8);
        open_pad(ports[i],0x124000+i*0x100);
    }
    for(unsigned i=0;i<4;i++) {
        state(0x124000+i*0x100);
        CHECK(g_eax==0 && polled_port==hosts[i]);
        CHECK(memcmp((void *)(g_xbox_mem_offset+0x10004),reports[hosts[i]]+2,18)==0);
    }
    reports[1][2]=0x80;
    for(unsigned i=0;i<4;i++) {
        state(0x124000+i*0x100);
        CHECK(MEM32(0x10000)==(hosts[i]==1 ? 2u : 1u));
    }
    /* Closing/reopening a single port preserves the topology for everyone. */
    g_esp=0x2000;MEM32(g_esp+4)=0x124100;sub_002B2B08();
    open_pad(1,0x125100);state(0x125100);CHECK(polled_port==1);
    CHECK(xbox_OhciMapGuestPort(0,1,2,0,2)==0);
    CHECK(xbox_OhciMapGuestPort(3,0,2,1,2)==0);
    CHECK(xbox_OhciMapGuestPort(0,0,2,0,2)==-1);
    CHECK(xbox_OhciMapGuestPort(4,0,4,0,4)==-1);
    free(memory);puts("Native input: four isolated controllers, topology/reopen order, buttons, signed axes, packet edges, exact output size and fallback passed");return 0;
}
