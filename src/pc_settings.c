/* Host options are loaded before any runtime subsystem reads its environment. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "pc_settings.h"

static struct {
    const wchar_t *key, *label;
    const char *env;
    int initial, minimum, maximum, value;
    HWND control;
} options[] = {
    {L"Fullscreen", L"Borderless fullscreen", "RECOMP_FULLSCREEN", 0, 0, 1},
    {L"Widescreen", L"Widescreen (16:9)", "RECOMP_WIDESCREEN", 1, 0, 1},
    {L"WindowWidth", L"Window width (640-7680 pixels)", "RECOMP_WINDOW_WIDTH", 960, 640, 7680},
    {L"WindowHeight", L"Window height (480-4320 pixels)", "RECOMP_WINDOW_HEIGHT", 540, 480, 4320},
    {L"RenderScale", L"Render scale (0 auto, 1-4 fixed)", "RECOMP_RENDER_SCALE", 0, 0, 4},
    {L"VSync", L"VSync (native graphics)", "RECOMP_VSYNC", 0, 0, 1},
    {L"ShowFPS", L"Show FPS in window title", "RECOMP_SHOW_FPS", 1, 0, 1},
    {L"MasterVolume", L"Master volume (0-100%)", "RECOMP_MASTER_VOLUME", 100, 0, 100},
    {L"MuteInBackground", L"Mute when game loses focus", "RECOMP_MUTE_BACKGROUND", 0, 0, 1},
    {L"Keyboard", L"Enable keyboard controls", "RECOMP_KEYBOARD", 1, 0, 1},
    {L"LeftDeadzone", L"Left stick deadzone (0-95%)", "RECOMP_LEFT_DEADZONE", 0, 0, 95},
    {L"RightDeadzone", L"Right stick deadzone (0-95%)", "RECOMP_RIGHT_DEADZONE", 0, 0, 95},
    {L"InvertCameraY", L"Invert right stick Y", "RECOMP_INVERT_CAMERA_Y", 0, 0, 1},
    {L"FrameRateLimit", L"Frame rate cap (0 unlimited, 1-1000)", "RECOMP_FRAME_RATE_LIMIT", 0, 0, 1000},
};
#define OPTION_COUNT (sizeof(options) / sizeof(options[0]))
static wchar_t settings_path[MAX_PATH];

static void update_controls(void)
{
    for (size_t i = 0; i < OPTION_COUNT; i++) {
        wchar_t text[32];
        if (options[i].maximum == 1)
            SendMessageW(options[i].control, BM_SETCHECK, options[i].value ? BST_CHECKED : BST_UNCHECKED, 0);
        else {
            swprintf(text, 32, L"%d", options[i].value);
            SetWindowTextW(options[i].control, text);
        }
    }
}

int cttr_pc_settings_get(unsigned index)
{
    return index < OPTION_COUNT ? options[index].value : 0;
}

int cttr_pc_settings_save(const int values[PC_SETTING_COUNT])
{
    wchar_t temporary[MAX_PATH + 32];
    swprintf(temporary, MAX_PATH + 32, L"%ls.%lu.tmp", settings_path, GetCurrentProcessId());
    for (size_t i = 0; i < OPTION_COUNT; i++)
        if (values[i] < options[i].minimum || values[i] > options[i].maximum) return 0;
    DeleteFileW(temporary);
    for (size_t i = 0; i < OPTION_COUNT; i++) {
        wchar_t text[32];
        swprintf(text, 32, L"%d", values[i]);
        if (!WritePrivateProfileStringW(L"PC", options[i].key, text, temporary))
            goto failed;
    }
    WritePrivateProfileStringW(NULL, NULL, NULL, temporary);
    if (MoveFileExW(temporary, settings_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        for (size_t i = 0; i < OPTION_COUNT; i++) options[i].value = values[i];
        return 1;
    }
failed:
    DeleteFileW(temporary);
    return 0;
}

static int save_settings(HWND window)
{
    int values[PC_SETTING_COUNT];
    for (size_t i = 0; i < OPTION_COUNT; i++) {
        wchar_t text[64], *end;
        long value;
        if (options[i].maximum == 1)
            value = SendMessageW(options[i].control, BM_GETCHECK, 0, 0) == BST_CHECKED;
        else {
            GetWindowTextW(options[i].control, text, 64);
            value = wcstol(text, &end, 10);
            if (!*text || *end || value < options[i].minimum || value > options[i].maximum) {
                MessageBoxW(window, options[i].label, L"Enter a value in the displayed range", MB_ICONWARNING);
                SetFocus(options[i].control);
                return 0;
            }
        }
        values[i] = (int)value;
    }
    if (cttr_pc_settings_save(values)) return 1;
    MessageBoxW(window, L"Could not save settings. Check that the settings folder is writable.", L"CTTR settings", MB_ICONERROR);
    return 0;
}

static LRESULT CALLBACK settings_proc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    switch (message) {
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDOK:
            if (save_settings(window)) DestroyWindow(window);
            return 0;
        case IDCANCEL:
            DestroyWindow(window);
            return 0;
        case 100:
            for (size_t i = 0; i < OPTION_COUNT; i++) options[i].value = options[i].initial;
            update_controls();
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

/* Returns zero after the standalone settings editor closes. Environment
 * overrides take priority during gameplay, preserving diagnostic launchers. */
int cttr_pc_settings(int edit)
{
    DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", settings_path, MAX_PATH);
    if (!length || length > MAX_PATH - 24) {
        if (edit) MessageBoxW(NULL, L"LOCALAPPDATA is unavailable. Could not locate the settings folder.", L"CTTR settings", MB_ICONERROR);
        return !edit;
    }
    wcscat_s(settings_path, MAX_PATH, L"\\CTTR");
    CreateDirectoryW(settings_path, NULL);
    wcscat_s(settings_path, MAX_PATH, L"\\settings.ini");
    for (size_t i = 0; i < OPTION_COUNT; i++) {
        wchar_t text[64], *end;
        long value;
        GetPrivateProfileStringW(L"PC", options[i].key, L"", text, 64, settings_path);
        value = wcstol(text, &end, 10);
        options[i].value = *text && !*end && value >= options[i].minimum && value <= options[i].maximum
            ? (int)value : options[i].initial;
        if (!edit && !getenv(options[i].env)) {
            char number[32];
            snprintf(number, sizeof number, "%d", options[i].value);
            _putenv_s(options[i].env, number);
        }
        if (!edit) {
            const char *override = getenv(options[i].env);
            char *tail;
            long number = override ? strtol(override, &tail, 10) : options[i].value;
            if (override && *override && !*tail && number >= options[i].minimum && number <= options[i].maximum)
                options[i].value = (int)number;
        }
    }
    if (edit) {
        WNDCLASSW cls = {0};
        HWND window;
        MSG message;
        cls.lpfnWndProc = settings_proc;
        cls.hInstance = GetModuleHandleW(NULL);
        cls.hCursor = LoadCursor(NULL, IDC_ARROW);
        cls.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        cls.lpszClassName = L"CTTRSettings";
        RegisterClassW(&cls);
        window = CreateWindowW(cls.lpszClassName, L"Crash Tag Team Racing - PC settings", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
            CW_USEDEFAULT, CW_USEDEFAULT, 530, 610, NULL, NULL, cls.hInstance, NULL);
        if (!window) return 0;
        for (size_t i = 0; i < OPTION_COUNT; i++) {
            int y = 18 + (int)i * 32;
            int boolean = options[i].maximum == 1;
            if (!boolean)
                CreateWindowW(L"STATIC", options[i].label, WS_CHILD | WS_VISIBLE, 20, y + 4, 355, 24, window, NULL, cls.hInstance, NULL);
            options[i].control = CreateWindowW(boolean ? L"BUTTON" : L"EDIT", boolean ? options[i].label : L"",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | (boolean ? BS_AUTOCHECKBOX : WS_BORDER | ES_NUMBER),
                boolean ? 20 : 390, y, boolean ? 460 : 85, 26, window, (HMENU)(INT_PTR)(200 + i), cls.hInstance, NULL);
        }
        CreateWindowW(L"STATIC", L"Changes apply on the next launch. 0 deadzone preserves game input.", WS_CHILD | WS_VISIBLE,
            20, 480, 475, 32, window, NULL, cls.hInstance, NULL);
        CreateWindowW(L"BUTTON", L"Restore defaults", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 20, 525, 145, 30, window, (HMENU)100, cls.hInstance, NULL);
        CreateWindowW(L"BUTTON", L"Save", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 290, 525, 90, 30, window, (HMENU)IDOK, cls.hInstance, NULL);
        CreateWindowW(L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 390, 525, 90, 30, window, (HMENU)IDCANCEL, cls.hInstance, NULL);
        update_controls();
        ShowWindow(window, SW_SHOW);
        while (GetMessageW(&message, NULL, 0, 0) > 0) {
            if (!IsDialogMessageW(window, &message)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
        return 0;
    }
    return 1;
}
