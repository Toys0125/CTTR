#include "recomp/gen/recomp_funcs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

RECOMP_TLS uint32_t g_eax,g_ecx,g_edx,g_esp,g_ebp,g_ebx,g_esi,g_edi;
ptrdiff_t g_xbox_mem_offset;
static unsigned original_reports,original_completions;
void sub_002B36C0_gen(void){original_reports++;g_eax=123;g_esp+=4;}
void sub_002B86CE_gen(void){original_completions++;g_esp+=4;}
extern void sub_002B36C0(void);
extern void sub_002B86CE(void);
#define CHECK(c) do{if(!(c)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c);exit(1);}}while(0)

static void report(uint32_t length,int valid)
{
    unsigned before=original_reports;
    g_ecx=0x5000;g_eax=999;g_esp=0x2000;
    g_ebx=11;g_esi=22;g_edi=33;g_ebp=44;g_edx=55;
    MEM32(g_ecx+0x66)=length;
    const void *previous_state=(const void *)XBOX_PTR(g_ecx+0x14);
    unsigned char previous[32];memcpy(previous,previous_state,sizeof previous);
    sub_002B36C0();
    CHECK(original_reports==before+(valid?1:0));
    CHECK(g_esp==0x2004 && g_eax==(valid?123:0));
    CHECK(g_ebx==11 && g_esi==22 && g_edi==33 && g_ebp==44 && g_edx==55);
    CHECK(memcmp(previous,previous_state,sizeof previous)==0);
}

int main(void)
{
    void *memory=calloc(1,0x20000);CHECK(memory);g_xbox_mem_offset=(ptrdiff_t)memory;
    const char *path="input-report-guard-test.log";remove(path);
    _putenv_s("RECOMP_INPUT_FAULT_LOG",path);
    _putenv_s("RECOMP_INPUT_DIAGNOSTICS","0");
    g_ecx=0x4000;g_edx=0x6000;g_esp=0x2000;sub_002B86CE();
    CHECK(original_completions==1 && g_esp==0x2004);
    report(0,1);report(1,1);report(2,1);report(20,1);report(32,1);
    _putenv_s("RECOMP_INPUT_DIAGNOSTICS","1");
    MEM32(0x6018)=0x5052;MEM32(0x6004)=0x800000CE;MEM32(0x600C)=0x800000D9;
    MEM8(0x601D)=32;
    MEM32(0x5066)=20;
    MEM32(0x506A)=0x5032;
    for(unsigned i=0;i<40;i++) {
        g_ecx=0x4000;g_edx=0x6000;g_esp=0x2000;sub_002B86CE();
        CHECK(g_esp==0x2004);
    }
    memset((void *)XBOX_PTR(0x5014),0xA5,32);
    report(0xFFFFFF46,0);report(33,0);report(0xFFFFFFFF,0);
    /* A corrupt pointer must also log safely without attempting the copy. */
    unsigned before=original_reports;
    g_ecx=0xFFFFFFF0;g_esp=0x2000;sub_002B36C0();
    CHECK(original_reports==before && g_esp==0x2004 && g_eax==0);
    FILE *stream=fopen(path,"rb");CHECK(stream);
    char text[65536];size_t n=fread(text,1,sizeof text-1,stream);text[n]=0;fclose(stream);
    CHECK(strstr(text,"length=FFFFFF46"));
    CHECK(strstr(text,"capacity=32 action=drop-report"));
    CHECK(strstr(text,"object_bytes=") && strstr(text,"guest_stack="));
    CHECK(strstr(text,"count=32") && strstr(text,"completion=39"));
    CHECK(!strstr(text,"completion=0 "));
    CHECK(strstr(text,"td_bytes=") && strstr(text,"urb_bytes="));
    CHECK(strstr(text,"td_cc=0 td_cbp=800000CE td_be=800000D9 td_length=32 urb=00005052 matches_report=1"));
    CHECK(strstr(text,"urb_length_before=00000014 urb_buffer=00005032"));
    CHECK(strstr(text,"object=FFFFFFF0 length=00000000 readable=0"));
    remove(path);free(memory);
    puts("Input report guard: valid packets, corrupt lengths/pointers, bounded completion history, persistent logs and guest ABI passed");
    return 0;
}
