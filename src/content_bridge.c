#include "content_bridge.h"
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

extern int (*g_xbox_disc_path_hook)(const char *, WCHAR *, DWORD);

#define CONTENT_PATH_CAPACITY 1024
static WCHAR content_root[CONTENT_PATH_CAPACITY];
static size_t content_root_length;

int cttr_content_enabled(void)
{
    return content_root_length != 0;
}

int cttr_content_level_available(const char *name)
{
    if(!cttr_content_enabled() || !name) return 0;
    static const char *levels[]={"bonus11","bonus1_arena","bonus2_arena","egypt_arena"};
    for(size_t i=0;i<sizeof(levels)/sizeof(levels[0]);i++)
        if(!strcmp(name,levels[i])) return 1;
    return 0;
}

int cttr_content_vehicle_available(const char *name)
{
    if(!cttr_content_enabled() || !name) return 0;
    static const char *vehicles[]={"testcar4","ncroadst","pasadenaspeed","cuhalftr","ninacar"};
    for(size_t i=0;i<sizeof(vehicles)/sizeof(vehicles[0]);i++)
        if(!strcmp(name,vehicles[i])) return 1;
    return 0;
}

static int final_path(const WCHAR *path, WCHAR *result, int directory)
{
    HANDLE file=CreateFileW(path, FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
        directory ? FILE_FLAG_BACKUP_SEMANTICS : FILE_ATTRIBUTE_NORMAL, NULL);
    if(file==INVALID_HANDLE_VALUE) return 0;
    BY_HANDLE_FILE_INFORMATION info;
    int valid=GetFileInformationByHandle(file,&info) &&
        (!!(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)==!!directory);
    DWORD count=valid ? GetFinalPathNameByHandleW(file,result,CONTENT_PATH_CAPACITY,
                                                FILE_NAME_NORMALIZED|VOLUME_NAME_DOS) : 0;
    CloseHandle(file);
    return count && count<CONTENT_PATH_CAPACITY;
}

static int installed(const WCHAR *root)
{
    WCHAR marker[CONTENT_PATH_CAPACITY];
    if(wcslen(root)+sizeof(L"\\installed.txt")/sizeof(WCHAR)>CONTENT_PATH_CAPACITY) return 0;
    if(swprintf_s(marker,CONTENT_PATH_CAPACITY,L"%s\\installed.txt",root)<0) return 0;
    FILE *file=_wfopen(marker,L"rb");
    if(!file) return 0;
    char text[64]={0};
    size_t count=fread(text,1,sizeof(text)-1,file);
    int extra=fgetc(file);
    fclose(file);
    const char expected[]="CTTR_EXTRA_CONTENT_V1";
    size_t length=sizeof(expected)-1;
    if(count<length || extra!=EOF || memcmp(text,expected,length)) return 0;
    for(size_t i=length;i<count;i++)
        if(text[i]!=' ' && text[i]!='\t' && text[i]!='\r' && text[i]!='\n') return 0;
    return 1;
}

void cttr_content_init(void)
{
    content_root[0]=0;
    content_root_length=0;
    g_xbox_disc_path_hook=NULL;
    WCHAR disabled[16];
    if(GetEnvironmentVariableW(L"CTTR_EXTRA_CONTENT",disabled,16)==1 && disabled[0]==L'0') return;

    WCHAR root[CONTENT_PATH_CAPACITY];
    DWORD count=GetEnvironmentVariableW(L"CTTR_CONTENT_DIR",root,CONTENT_PATH_CAPACITY);
    if(count>=CONTENT_PATH_CAPACITY) return;
    if(count) {
        /* An explicit relative root must not depend on the launch directory. */
        if(!((iswalpha(root[0]) && root[1]==L':' && (root[2]==L'\\' || root[2]==L'/')) ||
             (root[0]==L'\\' && root[1]==L'\\'))) return;
    } else {
        count=GetModuleFileNameW(NULL,root,CONTENT_PATH_CAPACITY);
        if(!count || count>=CONTENT_PATH_CAPACITY) return;
        WCHAR *slash=wcsrchr(root,L'\\');
        if(!slash) return;
        *slash=0;
        if(wcslen(root)+sizeof(L"\\..\\..\\content")/sizeof(WCHAR)>CONTENT_PATH_CAPACITY) return;
        wcscat_s(root,CONTENT_PATH_CAPACITY,L"\\..\\..\\content");
    }
    WCHAR absolute[CONTENT_PATH_CAPACITY];
    count=GetFullPathNameW(root,CONTENT_PATH_CAPACITY,absolute,NULL);
    if(!count || count>=CONTENT_PATH_CAPACITY || !installed(absolute) ||
       !final_path(absolute,content_root,1)) {
        content_root[0]=0;
        return;
    }
    content_root_length=wcslen(content_root);
    while(content_root_length && content_root[content_root_length-1]==L'\\')
        content_root[--content_root_length]=0;
    g_xbox_disc_path_hook=cttr_content_translate;
    fprintf(stderr,"[CONTENT] Installed content overlay: %ls\n",absolute);
}

int cttr_content_translate(const char *guest_path, WCHAR *host_path, DWORD capacity)
{
    if(!content_root_length || !guest_path || !host_path || !capacity) return 0;
    const char *relative;
    if(!_strnicmp(guest_path,"D:\\",3)) relative=guest_path+3;
    else if(!_strnicmp(guest_path,"\\Device\\CdRom0\\",15)) relative=guest_path+15;
    else return 0;
    if(!*relative || *relative=='/' || *relative=='\\') return 0;
    /* Disc members are relative paths, without alternate streams or escapes. */
    const char *segment=relative;
    for(const char *p=relative;;p++) {
        if(*p==':' || *p=='*' || *p=='?' || *p=='"' || *p=='<' || *p=='>' || *p=='|') return 0;
        if(!*p || *p=='/' || *p=='\\') {
            size_t n=(size_t)(p-segment);
            if(!n || (n==1 && segment[0]=='.') ||
               (n==2 && segment[0]=='.' && segment[1]=='.') ||
               segment[n-1]=='.' || segment[n-1]==' ') return 0;
            if(!*p) break;
            segment=p+1;
        }
    }
    WCHAR member[CONTENT_PATH_CAPACITY],joined[CONTENT_PATH_CAPACITY],resolved[CONTENT_PATH_CAPACITY];
    if(!MultiByteToWideChar(CP_ACP,0,relative,-1,member,CONTENT_PATH_CAPACITY)) return 0;
    for(WCHAR *p=member;*p;p++) if(*p==L'/') *p=L'\\';
    if(content_root_length+wcslen(member)+2>CONTENT_PATH_CAPACITY) return 0;
    swprintf_s(joined,CONTENT_PATH_CAPACITY,L"%s\\%s",content_root,member);
    if(!final_path(joined,resolved,0) ||
       _wcsnicmp(resolved,content_root,content_root_length) ||
       resolved[content_root_length]!=L'\\' || wcslen(resolved)+1>capacity) return 0;
    wcscpy_s(host_path,capacity,resolved);
    return 1;
}
