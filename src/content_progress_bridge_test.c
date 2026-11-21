#include "recomp/gen/recomp_funcs.h"
#include "content_progress_bridge.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

RECOMP_TLS uint32_t g_eax,g_ecx,g_esp;
ptrdiff_t g_xbox_mem_offset;
static int enabled=1,delegated,serialized;
static uint32_t next_allocation=0x10000;
static WCHAR directory[MAX_PATH];
#define CHECK(c) do { if(!(c)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c); exit(1); } } while(0)
int cttr_content_enabled(void) { return enabled; }
uint32_t xbox_HeapAlloc(uint32_t size,uint32_t alignment)
{
    CHECK(alignment==16 && size==4096);
    uint32_t at=next_allocation; next_allocation+=size; CHECK(next_allocation<0x20000); return at;
}
BOOL xbox_translate_path(const char *path,WCHAR *out,DWORD count)
{
    CHECK(!strcmp(path,"\\Device\\Harddisk0\\Partition1\\UDATA\\56550041"));
    CHECK(wcslen(directory)<count); wcscpy_s(out,count,directory); return TRUE;
}
void sub_0011C840_gen(void) { delegated++; g_eax=0x34E970; g_esp+=12; }
void sub_0011C890_gen(void) { delegated++; g_eax=0x34D770; g_esp+=16; }
void sub_0011C930_gen(void) { g_esp+=8; }
void sub_0011C9B0_gen(void) { serialized++; g_esp+=8; }
void sub_0011CAD0_gen(void) { g_esp+=16; }
void sub_0011CC00_gen(void) { g_esp+=20; }
void sub_0011CCB0_gen(void) { g_esp+=20; }
static uint64_t uid(const char *text)
{
    uint64_t value=0; while(*text) value=value*65599u^(unsigned char)*text++; return value;
}
static void write_uid(uint32_t at,uint64_t value)
{
    MEM32(at)=(uint32_t)value; MEM32(at+4)=(uint32_t)(value>>32);
}
static uint32_t lookup(const char *course,int statistics,unsigned kind)
{
    g_ecx=0x123456; g_esp=0x8000;
    MEM32(g_esp+4)=kind; MEM32(g_esp+8)=0x9000; MEM32(g_esp+12)=0x9010;
    write_uid(0x9000,uid(course)); write_uid(0x9010,uid("timetrial"));
    if(statistics) sub_0011C890(); else sub_0011C840();
    CHECK(g_ecx==0x123456 && g_esp==0x8000+(statistics ? 16 : 12));
    return g_eax;
}
int main(void)
{
    void *memory=calloc(1,0x360000); CHECK(memory); g_xbox_mem_offset=(ptrdiff_t)memory;
    WCHAR temporary[MAX_PATH],test_root[MAX_PATH]; CHECK(GetTempPathW(MAX_PATH,temporary));
    CHECK(GetTempFileNameW(temporary,L"ctp",0,test_root));
    CHECK(DeleteFileW(test_root)); CHECK(CreateDirectoryW(test_root,NULL));
    swprintf_s(directory,MAX_PATH,L"%s\\UDATA\\56550041",test_root);
    MEM32(0x3416C8)=0x20000; MEM32(0x20010)=0x21000; MEM32(0x2108C)=0;
    MEM32(0x32083C)=1; MEM32(0x320840)=1;
    write_uid(0x34E970,uid("adventure1")); MEM32(0x34E978)=0;
    MEM32(0x34E97C)=500; MEM32(0x34E99C)=3; MEM8(0x34E9A0)=1;
    write_uid(0x34D770,uid("adventure1")); write_uid(0x34D778,uid("timetrial"));
    MEM32(0x34D780)=0; MEM32(0x34D784)=40; MEM32(0x34D7A4)=200;
    MEM32(0x34D7A8)=9999; MEM8(0x34D7AC)=1;
    unsigned char native_payout[56],native_statistics[64];
    memcpy(native_payout,(void *)XBOX_PTR(0x34E970),56);
    memcpy(native_statistics,(void *)XBOX_PTR(0x34D770),64);
    CHECK(lookup("adventure1",0,0)==0x34E970 && delegated==1);
    CHECK(lookup("adventure1",1,0)==0x34D770 && delegated==2);
    enabled=0; CHECK(lookup("bonus11",1,0)==0x34D770 && delegated==3); enabled=1;
    uint32_t payout=lookup("bonus11",0,0),stats=lookup("bonus11",1,0);
    CHECK(payout!=0x34E970 && stats!=0x34D770 && payout!=stats);
    CHECK(MEM32(payout+0xC)==500 && MEM32(payout+0x2C)==8 && MEM8(payout+0x30)==0);
    CHECK(MEM32(stats+0x14)==40 && MEM32(stats+0x34)==200);
    CHECK(MEM32(stats+0x38)==40 && MEM8(stats+0x3C)==0);
    CHECK(lookup("bonus11",1,0)==stats);
    CHECK(lookup("bonus2_arena",1,0)!=stats);
    CHECK(lookup("bonus11",1,1)!=stats);
    MEM32(stats+0x38)=1234; MEM8(stats+0x3C)=1; MEM32(payout+0x2C)=4;
    g_esp=0x8000; sub_0011C9B0(); CHECK(g_esp==0x8008 && serialized==1);
    WCHAR path[MAX_PATH]; swprintf_s(path,MAX_PATH,L"%s\\CTTR-extra-profile-0.bin",directory);
    CHECK(GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES);
    cttr_content_progress_forget();
    stats=lookup("bonus11",1,0); payout=lookup("bonus11",0,0);
    CHECK(MEM32(stats+0x38)==1234 && MEM8(stats+0x3C)==1 && MEM32(payout+0x2C)==4);
    MEM32(0x2108C)=1;
    uint32_t profile1=lookup("bonus11",1,0);
    CHECK(MEM32(profile1+0x38)==40 && MEM8(profile1+0x3C)==0);
    MEM32(profile1+0x38)=777; cttr_content_progress_flush();
    MEM32(0x2108C)=0; stats=lookup("bonus11",1,0); CHECK(MEM32(stats+0x38)==1234);
    CHECK(!memcmp(native_payout,(void *)XBOX_PTR(0x34E970),56));
    CHECK(!memcmp(native_statistics,(void *)XBOX_PTR(0x34D770),64));
    CHECK(MEM32(0x32083C)==1 && MEM32(0x320840)==1);
    MEM32(0x2108C)=2;
    swprintf_s(path,MAX_PATH,L"%s\\CTTR-extra-profile-2.bin",directory);
    FILE *file=_wfopen(path,L"wb"); CHECK(file); fputs("invalid",file); fclose(file);
    stats=lookup("bonus11",1,0); CHECK(MEM32(stats+0x38)==40);
    for(unsigned i=0;i<3;i++) {
        swprintf_s(path,MAX_PATH,L"%s\\CTTR-extra-profile-%u.bin",directory,i);
        CHECK(DeleteFileW(path));
    }
    CHECK(RemoveDirectoryW(directory));
    swprintf_s(path,MAX_PATH,L"%s\\UDATA",test_root); CHECK(RemoveDirectoryW(path));
    CHECK(RemoveDirectoryW(test_root));
    free(memory);
    puts("Extra-course progress: lookup ABI, native-array isolation, independent courses/modes, per-profile persistence and corrupt-file rejection passed");
    return 0;
}
