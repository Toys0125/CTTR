/* Extra courses must never fall through the retail record lookup's
 * adventure1 fallback. Their records and save payload remain separate. */
#include "recomp/gen/recomp_funcs.h"
#include "content_progress_bridge.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

extern int cttr_content_enabled(void);
extern uint32_t xbox_HeapAlloc(uint32_t size,uint32_t alignment);
extern BOOL xbox_translate_path(const char *,WCHAR *,DWORD);
extern void sub_0011C840_gen(void),sub_0011C890_gen(void);
extern void sub_0011C930_gen(void),sub_0011C9B0_gen(void);
extern void sub_0011CAD0_gen(void),sub_0011CC00_gen(void),sub_0011CCB0_gen(void);

enum { RECORD_CAPACITY=64, RECORD_SIZE=64 };
typedef struct {
    uint32_t category,kind;
    uint64_t course,variant;
} RecordKey;
typedef struct {
    RecordKey key;
    uint32_t value,flags;
} DiskRecord;
typedef struct {
    char magic[8];
    uint32_t count,checksum;
} DiskHeader;
static uint32_t records;
static RecordKey keys[RECORD_CAPACITY];
static unsigned record_count;
static int profile=-2;
static WCHAR profile_path[1024];
static uint32_t last_checksum;
static int have_checksum;

static uint64_t uid(const char *name)
{
    uint64_t value=0;
    while(*name) value=value*65599u^(unsigned char)*name++;
    return value;
}
static uint64_t guest_uid(uint32_t address)
{
    return (uint64_t)MEM32(address)|((uint64_t)MEM32(address+4)<<32);
}
static int extra_course(uint64_t course)
{
    return course==uid("bonus11") || course==uid("bonus2_arena");
}
static uint32_t checksum(const void *data,size_t length)
{
    uint32_t value=2166136261u;
    const unsigned char *bytes=data;
    for(size_t i=0;i<length;i++) value=(value^bytes[i])*16777619u;
    return value;
}
static int current_profile(void)
{
    /* PlayerManager_Get -> GetPlayer(0) -> GetSlotIndex(), pinned retail ABI. */
    uint32_t manager=MEM32(0x3416C8);
    if(manager<0x10000 || manager>0x3FFFF00) return -1;
    uint32_t player=MEM32(manager+0x10);
    if(player<0x10000 || player>0x3FFFF00) return -1;
    int slot=(int32_t)MEM32(player+0x8C);
    return slot>=0 && slot<100 ? slot : -1;
}
static uint32_t find_template(const RecordKey *key)
{
    uint32_t base=key->category ? 0x34D770 : 0x34E970;
    uint32_t count=MEM32(key->category ? 0x320840 : 0x32083C);
    unsigned stride=key->category ? 0x40 : 0x38;
    unsigned type_offset=key->category ? 0x10 : 8;
    uint64_t reference=uid(key->course==uid("bonus2_arena") ? "bonus1_arena" : "adventure1");
    uint32_t fallback=base;
    if(count>128) return base;
    for(unsigned i=0;i<count;i++) {
        uint32_t at=base+i*stride;
        if(MEM32(at+type_offset)!=key->kind) continue;
        if(key->category && guest_uid(at+8)!=key->variant) continue;
        fallback=at;
        if(guest_uid(at)==reference) return at;
    }
    return fallback;
}
static uint32_t create_record(const RecordKey *key)
{
    if(record_count==RECORD_CAPACITY) {
        fprintf(stderr,"[CONTENT] Extra-course record capacity exhausted; refusing retail fallback\n");
        abort();
    }
    uint32_t at=records+record_count*RECORD_SIZE;
    uint32_t source=find_template(key);
    memset((void *)XBOX_PTR(at),0,RECORD_SIZE);
    memcpy((void *)XBOX_PTR(at),(const void *)XBOX_PTR(source),key->category ? 0x40 : 0x38);
    MEM32(at)=(uint32_t)key->course; MEM32(at+4)=(uint32_t)(key->course>>32);
    if(key->category) {
        MEM32(at+8)=(uint32_t)key->variant; MEM32(at+12)=(uint32_t)(key->variant>>32);
        MEM32(at+0x10)=key->kind;
        MEM32(at+0x38)=MEM32(at+0x14); /* Original best-score reset value. */
        MEM8(at+0x3C)=0;
    } else {
        MEM32(at+8)=key->kind;
        MEM32(at+0x2C)=8; MEM8(at+0x30)=0; /* Retail reset defaults. */
    }
    keys[record_count++]=*key;
    fprintf(stderr,"[CONTENT PROGRESS] Isolated %s record: profile %d, category %u, mode %u\n",
        key->course==uid("bonus11") ? "bonus11" : "bonus2_arena",profile,key->category,key->kind);
    return at;
}
static int create_directory_tree(const WCHAR *root)
{
    WCHAR path[900];
    if(wcslen(root)>=900) return 0;
    wcscpy_s(path,900,root);
    /* Translation provides an absolute native userdata path. Attempt each
     * prefix; existing drive/UNC roots need no special creation. */
    for(WCHAR *at=path+3;*at;at++) if(*at==L'\\' || *at==L'/') {
        WCHAR separator=*at; *at=0; CreateDirectoryW(path,NULL); *at=separator;
    }
    CreateDirectoryW(path,NULL);
    DWORD attributes=GetFileAttributesW(path);
    return attributes!=INVALID_FILE_ATTRIBUTES && (attributes&FILE_ATTRIBUTE_DIRECTORY);
}
static void save_profile(void)
{
    if(!records || !profile_path[0] || !record_count) return;
    DiskRecord disk[RECORD_CAPACITY];
    memset(disk,0,sizeof(disk));
    for(unsigned i=0;i<record_count;i++) {
        uint32_t at=records+i*RECORD_SIZE;
        disk[i].key=keys[i];
        disk[i].value=MEM32(at+(keys[i].category ? 0x38 : 0x2C));
        disk[i].flags=!!MEM8(at+(keys[i].category ? 0x3C : 0x30));
    }
    size_t bytes=record_count*sizeof(disk[0]);
    uint32_t hash=checksum(disk,bytes);
    if(have_checksum && hash==last_checksum) return;
    DiskHeader header={{'C','T','T','R','X','T','R','1'},record_count,hash};
    WCHAR temporary[1100];
    if(swprintf_s(temporary,1100,L"%s.%lu.tmp",profile_path,GetCurrentProcessId())<0) return;
    FILE *file=_wfopen(temporary,L"wb");
    if(!file) return;
    int good=fwrite(&header,1,sizeof(header),file)==sizeof(header) && fwrite(disk,1,bytes,file)==bytes;
    if(fclose(file)) good=0;
    if(good && MoveFileExW(temporary,profile_path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        last_checksum=hash; have_checksum=1;
    } else {
        DeleteFileW(temporary);
        fprintf(stderr,"[CONTENT] Could not save extra-course progress\n");
    }
}
static void load_profile(void)
{
    if(!profile_path[0]) return;
    FILE *file=_wfopen(profile_path,L"rb");
    if(!file) return;
    DiskHeader header;
    DiskRecord disk[RECORD_CAPACITY];
    int good=fread(&header,1,sizeof(header),file)==sizeof(header) &&
        !memcmp(header.magic,"CTTRXTR1",8) && header.count<=RECORD_CAPACITY;
    size_t bytes=good ? header.count*sizeof(disk[0]) : 0;
    if(good) good=fread(disk,1,bytes,file)==bytes && fgetc(file)==EOF && checksum(disk,bytes)==header.checksum;
    fclose(file);
    if(good) for(unsigned i=0;i<header.count;i++) {
        if(disk[i].key.category>1 || !extra_course(disk[i].key.course) || disk[i].flags>1) good=0;
        for(unsigned j=0;j<i;j++) if(!memcmp(&disk[i].key,&disk[j].key,sizeof(RecordKey))) good=0;
    }
    if(!good) { fprintf(stderr,"[CONTENT] Invalid extra-course progress ignored\n"); return; }
    for(unsigned i=0;i<header.count;i++) {
        uint32_t at=create_record(&disk[i].key);
        MEM32(at+(disk[i].key.category ? 0x38 : 0x2C))=disk[i].value;
        MEM8(at+(disk[i].key.category ? 0x3C : 0x30))=(uint8_t)disk[i].flags;
    }
    last_checksum=header.checksum; have_checksum=1;
}
static void select_profile(void)
{
    int slot=current_profile();
    if(profile==slot && records) return;
    save_profile();
    if(!records) {
        records=xbox_HeapAlloc(RECORD_CAPACITY*RECORD_SIZE,16);
        if(!records) { fprintf(stderr,"[CONTENT] Cannot allocate isolated course records\n"); abort(); }
    }
    profile=slot; record_count=0; have_checksum=0; profile_path[0]=0;
    if(slot>=0) {
        WCHAR root[900];
        if(xbox_translate_path("\\Device\\Harddisk0\\Partition1\\UDATA\\56550041",root,900) &&
           create_directory_tree(root)) {
            swprintf_s(profile_path,1024,L"%s\\CTTR-extra-profile-%d.bin",root,slot);
        }
    }
    fprintf(stderr,"[CONTENT PROGRESS] Selected save profile %d%s\n",slot,
        profile_path[0] ? " (separate persistent records)" : " (transient records)");
    load_profile();
}
static uint32_t lookup(const RecordKey *key)
{
    select_profile();
    for(unsigned i=0;i<record_count;i++)
        if(!memcmp(&keys[i],key,sizeof(*key))) return records+i*RECORD_SIZE;
    return create_record(key);
}
void cttr_content_progress_flush(void)
{
    if(cttr_content_enabled()) save_profile();
}
void sub_0011C840(void)
{
    uint32_t pointer=MEM32(g_esp+8);
    uint64_t course=guest_uid(pointer);
    if(cttr_content_enabled() && extra_course(course)) {
        RecordKey key={0,MEM32(g_esp+4),course,0};
        g_eax=lookup(&key); g_esp+=12;
    } else sub_0011C840_gen();
}
void sub_0011C890(void)
{
    uint64_t course=guest_uid(MEM32(g_esp+8));
    if(cttr_content_enabled() && extra_course(course)) {
        RecordKey key={1,MEM32(g_esp+4),course,guest_uid(MEM32(g_esp+12))};
        g_eax=lookup(&key); g_esp+=16;
    } else sub_0011C890_gen();
}
void sub_0011C9B0(void) { cttr_content_progress_flush(); sub_0011C9B0_gen(); }
void sub_0011C930(void)
{
    sub_0011C930_gen();
    /* Native profile loads do not change the sidecar's on-disk format. */
    if(records && cttr_content_enabled()) {
        save_profile(); profile=-2; select_profile();
    }
}
void sub_0011CAD0(void) { sub_0011CAD0_gen(); cttr_content_progress_flush(); }
void sub_0011CC00(void) { sub_0011CC00_gen(); cttr_content_progress_flush(); }
void sub_0011CCB0(void) { sub_0011CCB0_gen(); cttr_content_progress_flush(); }
#ifdef CTTR_CONTENT_PROGRESS_TEST
void cttr_content_progress_forget(void)
{
    records=0; record_count=0; profile=-2; profile_path[0]=0; have_checksum=0;
}
#endif
