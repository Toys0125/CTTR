#include "content_bridge.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

int (*g_xbox_disc_path_hook)(const char *, WCHAR *, DWORD);
#define CHECK(c) do { if(!(c)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c); exit(1); } } while(0)

static void write_file(const WCHAR *path,const char *data)
{
    FILE *file=_wfopen(path,L"wb");
    CHECK(file);
    CHECK(fwrite(data,1,strlen(data),file)==strlen(data));
    CHECK(fclose(file)==0);
}

int main(void)
{
    WCHAR temporary[MAX_PATH],root[MAX_PATH],marker[MAX_PATH],asset[MAX_PATH],directory[MAX_PATH];
    CHECK(GetTempPathW(MAX_PATH,temporary));
    CHECK(GetTempFileNameW(temporary,L"ctc",0,root));
    CHECK(DeleteFileW(root));
    CHECK(CreateDirectoryW(root,NULL));
    swprintf_s(marker,MAX_PATH,L"%s\\installed.txt",root);
    swprintf_s(directory,MAX_PATH,L"%s\\0",root);
    CHECK(CreateDirectoryW(directory,NULL));
    swprintf_s(asset,MAX_PATH,L"%s\\0\\0.rcf",root);
    write_file(asset,"private test archive");
    CHECK(SetEnvironmentVariableW(L"CTTR_CONTENT_DIR",root));
    CHECK(SetEnvironmentVariableW(L"CTTR_EXTRA_CONTENT",NULL));
    WCHAR actual[MAX_PATH]=L"untouched";

    cttr_content_init();
    CHECK(!g_xbox_disc_path_hook);
    CHECK(!cttr_content_enabled());
    CHECK(!cttr_content_level_available("bonus11"));
    CHECK(!cttr_content_vehicle_available("testcar4"));
    CHECK(!cttr_content_translate("D:\\0\\0.rcf",actual,MAX_PATH));
    write_file(marker,"CTTR_EXTRA_CONTENT_V1bad");
    cttr_content_init();
    CHECK(!g_xbox_disc_path_hook);
    write_file(marker,"CTTR_EXTRA_CONTENT_V1\r\n");
    cttr_content_init();
    CHECK(g_xbox_disc_path_hook==cttr_content_translate);
    CHECK(cttr_content_enabled());
    CHECK(cttr_content_level_available("bonus11"));
    CHECK(cttr_content_level_available("bonus1_arena"));
    CHECK(cttr_content_level_available("bonus2_arena"));
    CHECK(cttr_content_level_available("egypt_arena"));
    CHECK(!cttr_content_level_available("adventure1"));
    CHECK(!cttr_content_level_available("bonus11_suffix"));
    CHECK(!cttr_content_level_available(NULL));
    CHECK(cttr_content_vehicle_available("testcar4"));
    CHECK(cttr_content_vehicle_available("ncroadst"));
    CHECK(cttr_content_vehicle_available("pasadenaspeed"));
    CHECK(cttr_content_vehicle_available("cuhalftr"));
    CHECK(cttr_content_vehicle_available("ninacar"));
    CHECK(!cttr_content_vehicle_available("crashtripod"));
    CHECK(!cttr_content_vehicle_available("neochev"));
    CHECK(!cttr_content_vehicle_available("rallye"));
    CHECK(!cttr_content_vehicle_available("bonecar"));
    CHECK(!cttr_content_vehicle_available("organ"));
    CHECK(!cttr_content_vehicle_available("ninacar_suffix"));
    CHECK(!cttr_content_vehicle_available(NULL));
    CHECK(cttr_content_translate("D:\\0\\0.rcf",actual,MAX_PATH));
    CHECK(wcsstr(actual,L"\\0\\0.rcf"));
    CHECK(GetFileAttributesW(actual)!=INVALID_FILE_ATTRIBUTES);
    CHECK(cttr_content_translate("d:\\0/0.rcf",actual,MAX_PATH));
    CHECK(cttr_content_translate("\\Device\\CdRom0\\0\\0.rcf",actual,MAX_PATH));

    static const char *fallback[]={
        "D:\\missing.rcf", "D:\\0", "D:\\", "D:\\..\\outside.rcf",
        "D:\\0\\..\\installed.txt", "D:\\.\\installed.txt", "D:\\0\\0.rcf:stream",
        "D:\\\\0\\0.rcf", "D:\\0\\0.rcf.", "D:\\0\\0.rcf ",
        "U:\\0\\0.rcf", "T:\\0\\0.rcf", "Z:\\0\\0.rcf", "C:\\0\\0.rcf",
        "\\Device\\Harddisk0\\Partition1\\UDATA\\0\\0.rcf",
        "\\Device\\Harddisk0\\Partition1\\0\\0.rcf", "0\\0.rcf"
    };
    for(unsigned i=0;i<sizeof(fallback)/sizeof(fallback[0]);i++) {
        wcscpy_s(actual,MAX_PATH,L"untouched");
        CHECK(!cttr_content_translate(fallback[i],actual,MAX_PATH));
        CHECK(!wcscmp(actual,L"untouched"));
    }
    CHECK(!cttr_content_translate("D:\\0\\0.rcf",actual,4));
    CHECK(!cttr_content_translate(NULL,actual,MAX_PATH));
    CHECK(!cttr_content_translate("D:\\0\\0.rcf",NULL,MAX_PATH));

    CHECK(SetEnvironmentVariableW(L"CTTR_EXTRA_CONTENT",L"0"));
    cttr_content_init(); CHECK(!g_xbox_disc_path_hook);
    CHECK(SetEnvironmentVariableW(L"CTTR_EXTRA_CONTENT",NULL));
    CHECK(SetEnvironmentVariableW(L"CTTR_CONTENT_DIR",L"relative-content"));
    cttr_content_init(); CHECK(!g_xbox_disc_path_hook);

    /* Remove only the concrete files and empty directories created above. */
    CHECK(DeleteFileW(asset)); CHECK(DeleteFileW(marker));
    CHECK(RemoveDirectoryW(directory)); CHECK(RemoveDirectoryW(root));
    puts("Content overlay: activation marker, disc routing, fallback, path isolation and disable passed");
    return 0;
}
