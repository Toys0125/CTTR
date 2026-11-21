/* Isolated config regression. Never reads or writes the user's settings. */
#include "pc_settings.c"
#include <string.h>

static int failures;
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "line %d failed\n", __LINE__); failures++; } } while (0)

static void reload(void)
{
    for (size_t i = 0; i < OPTION_COUNT; i++) _putenv_s(options[i].env, "");
    CHECK(cttr_pc_settings(0));
}

int main(void)
{
    wchar_t base[MAX_PATH], root[MAX_PATH], folder[MAX_PATH], file[MAX_PATH];
    CHECK(GetTempPathW(MAX_PATH, base));
    CHECK(GetTempFileNameW(base, L"ctt", 0, root));
    CHECK(DeleteFileW(root));
    CHECK(CreateDirectoryW(root, NULL));
    CHECK(SetEnvironmentVariableW(L"LOCALAPPDATA", root));
    reload();
    CHECK(strcmp(getenv("RECOMP_MASTER_VOLUME"), "100") == 0);
    CHECK(strcmp(getenv("RECOMP_WINDOW_WIDTH"), "960") == 0);
    CHECK(cttr_pc_settings_get(PC_FRAME_RATE_LIMIT)==0);
    wcscpy_s(file, MAX_PATH, settings_path);
    CHECK(WritePrivateProfileStringW(L"PC", L"MasterVolume", L"37", file));
    CHECK(WritePrivateProfileStringW(L"PC", L"WindowWidth", L"1920", file));
    CHECK(WritePrivateProfileStringW(L"PC", L"Keyboard", L"0", file));
    reload();
    CHECK(strcmp(getenv("RECOMP_MASTER_VOLUME"), "37") == 0);
    CHECK(strcmp(getenv("RECOMP_WINDOW_WIDTH"), "1920") == 0);
    CHECK(strcmp(getenv("RECOMP_KEYBOARD"), "0") == 0);
    _putenv_s("RECOMP_MASTER_VOLUME", "82");
    CHECK(cttr_pc_settings(0));
    CHECK(strcmp(getenv("RECOMP_MASTER_VOLUME"), "82") == 0);
    CHECK(WritePrivateProfileStringW(L"PC", L"MasterVolume", L"999999999999999999999", file));
    CHECK(WritePrivateProfileStringW(L"PC", L"WindowWidth", L"1920garbage", file));
    CHECK(WritePrivateProfileStringW(L"PC", L"RightDeadzone", L"-1", file));
    reload();
    CHECK(strcmp(getenv("RECOMP_MASTER_VOLUME"), "100") == 0);
    CHECK(strcmp(getenv("RECOMP_WINDOW_WIDTH"), "960") == 0);
    CHECK(strcmp(getenv("RECOMP_RIGHT_DEADZONE"), "0") == 0);
    {
        int values[PC_SETTING_COUNT];
        for (unsigned i=0; i<PC_SETTING_COUNT; i++) values[i]=cttr_pc_settings_get(i);
        values[PC_MASTER_VOLUME]=61;
        values[PC_FRAME_RATE_LIMIT]=144;
        CHECK(cttr_pc_settings_save(values));
        reload();
        CHECK(cttr_pc_settings_get(PC_MASTER_VOLUME)==61);
        CHECK(cttr_pc_settings_get(PC_FRAME_RATE_LIMIT)==144);
        values[PC_FRAME_RATE_LIMIT]=1001;
        CHECK(!cttr_pc_settings_save(values));
        values[PC_FRAME_RATE_LIMIT]=144;
        values[PC_WINDOW_WIDTH]=0;
        CHECK(!cttr_pc_settings_save(values));
        reload();
        CHECK(cttr_pc_settings_get(PC_MASTER_VOLUME)==61);
        CHECK(cttr_pc_settings_get(PC_WINDOW_WIDTH)==960);
    }
    CHECK(DeleteFileW(file));
    swprintf(folder, MAX_PATH, L"%ls\\CTTR", root);
    CHECK(RemoveDirectoryW(folder));
    CHECK(RemoveDirectoryW(root));
    printf("PC settings regression %s\n", failures ? "FAILED" : "passed");
    return failures != 0;
}
