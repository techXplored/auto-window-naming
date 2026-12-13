/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 TechXplored
 * Original C implementation; uses only the Windows operating system APIs.
 */
#define UNICODE
#define _UNICODE
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <shellapi.h>
#include <initguid.h>
#include <oleacc.h>
#include <uiautomation.h>
#include "app.h"

#define APP_CLASS L"TechXplored.AutoWindowNaming.1"
#define APP_MUTEX L"Local\\TechXplored.AutoWindowNaming.1"
#define RUN_VALUE L"TechXplored Auto Window Naming"
#define RUN_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define POLL_MS 750
#define WM_TRAY (WM_APP + 1)
#define WM_CONTROL (WM_APP + 2)
#define CMD_REFRESH 1001
#define CMD_PAUSE 1002
#define CMD_RESUME 1003
#define CMD_STARTUP 1004
#define CMD_ABOUT 1005
#define CMD_EXIT 1006

/* Freestanding build: no C runtime or compiler runtime is linked. */
void *memset(void *destination, int value, size_t count) {
    volatile unsigned char *out = destination;
    while (count--) *out++ = (unsigned char)value;
    return destination;
}
void *memcpy(void *destination, const void *source, size_t count) {
    volatile unsigned char *out = destination;
    const volatile unsigned char *in = source;
    while (count--) *out++ = *in++;
    return destination;
}

typedef struct WindowEntry {
    HWND window;
    HWND renderer;
    DWORD pid;
    FILETIME created;
    BOOL seen;
    ULONGLONG refreshed;
    IUIAutomationElement *root;
} WindowEntry;

typedef struct TitleReader {
    IUIAutomation *uia;
    IUIAutomationCacheRequest *cache;
    IUIAutomationCondition *document;
    WindowEntry entries[MAX_WINDOWS];
    HANDLE report;
    BOOL apply;
    LONG found;
    LONG readable;
    WindowInfo windows[MAX_WINDOWS];
    int window_count;
} TitleReader;

static HINSTANCE g_instance;
static HWND g_window;
static HANDLE g_stop, g_refresh, g_worker;
static volatile LONG g_paused;
static UINT g_taskbar_created;
static NOTIFYICONDATAW g_tray;
static BOOL g_legacy_startup;

void copy_text(WCHAR *out, size_t capacity, const WCHAR *in) {
    size_t i = 0;
    if (!capacity) return;
    while (in && in[i] && i + 1 < capacity) { out[i] = in[i]; ++i; }
    out[i] = 0;
}

BOOL append_text(WCHAR *out, size_t capacity, const WCHAR *in) {
    size_t length = (size_t)lstrlenW(out), extra = (size_t)lstrlenW(in);
    if (length + extra >= capacity) return FALSE;
    copy_text(out + length, capacity - length, in);
    return TRUE;
}

static BOOL space_char(WCHAR c) {
    return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' || c == 0x00A0;
}

void normalize_title(WCHAR *out, size_t capacity, const WCHAR *in) {
    size_t length = 0;
    BOOL gap = FALSE;
    while (in && space_char(*in)) ++in;
    while (in && *in && length + 1 < capacity) {
        WCHAR c = *in++;
        if (c == L'\r' || c == L'\n' || c == L'\t') { gap = TRUE; continue; }
        if (gap && length && length + 2 < capacity) out[length++] = L' ';
        gap = FALSE;
        if (c >= 32) out[length++] = c;
    }
    while (length && space_char(out[length - 1])) --length;
    /* Do not leave a truncated UTF-16 surrogate pair. */
    if (length && out[length - 1] >= 0xD800 && out[length - 1] <= 0xDBFF) --length;
    out[length] = 0;
}

static void report_text(HANDLE file, const WCHAR *text) {
    static char buffer[16384];
    DWORD written;
    int length;
    if (!file || file == INVALID_HANDLE_VALUE) return;
    length = WideCharToMultiByte(CP_UTF8, 0, text, -1, buffer, sizeof(buffer), NULL, NULL);
    if (length > 1) WriteFile(file, buffer, (DWORD)length - 1, &written, NULL);
}

static void release_entry(WindowEntry *entry) {
    if (entry->root) IUIAutomationElement_Release(entry->root);
    memset(entry, 0, sizeof(*entry));
}

static BOOL init_reader(TitleReader *reader) {
    HRESULT result;
    IUIAutomation2 *timeouts = NULL;
    IUIAutomationCondition *type_condition = NULL, *id_condition = NULL;
    VARIANT value;
    memset(reader, 0, sizeof(*reader));
    result = CoCreateInstance(&CLSID_CUIAutomation8, NULL, CLSCTX_INPROC_SERVER,
                              &IID_IUIAutomation, (void **)&reader->uia);
    if (FAILED(result)) return FALSE;
    if (SUCCEEDED(IUIAutomation_QueryInterface(reader->uia, &IID_IUIAutomation2, (void **)&timeouts))) {
        IUIAutomation2_put_ConnectionTimeout(timeouts, 350);
        IUIAutomation2_put_TransactionTimeout(timeouts, 500);
        IUIAutomation2_Release(timeouts);
    }
    result = IUIAutomation_CreateCacheRequest(reader->uia, &reader->cache);
    if (FAILED(result)) return FALSE;
    IUIAutomationCacheRequest_AddProperty(reader->cache, UIA_ControlTypePropertyId);
    IUIAutomationCacheRequest_AddProperty(reader->cache, UIA_NamePropertyId);
    IUIAutomationCacheRequest_AddProperty(reader->cache, UIA_AutomationIdPropertyId);
    IUIAutomationCacheRequest_put_TreeScope(reader->cache, TreeScope_Element);
    {
        IUIAutomationCondition *control_view = NULL;
        if (SUCCEEDED(IUIAutomation_get_ControlViewCondition(reader->uia, &control_view))) {
            IUIAutomationCacheRequest_put_TreeFilter(reader->cache, control_view);
            IUIAutomationCondition_Release(control_view);
        }
    }
    memset(&value, 0, sizeof(value));
    value.vt = VT_I4;
    value.lVal = UIA_DocumentControlTypeId;
    result = IUIAutomation_CreatePropertyCondition(reader->uia, UIA_ControlTypePropertyId,
                                                  value, &type_condition);
    if (FAILED(result)) return FALSE;
    value.vt = VT_BSTR;
    value.bstrVal = SysAllocString(L"RootWebArea");
    if (!value.bstrVal) { IUIAutomationCondition_Release(type_condition); return FALSE; }
    result = IUIAutomation_CreatePropertyCondition(reader->uia, UIA_AutomationIdPropertyId,
                                                  value, &id_condition);
    SysFreeString(value.bstrVal);
    if (SUCCEEDED(result)) {
        result = IUIAutomation_CreateAndCondition(reader->uia, type_condition, id_condition,
                                                  &reader->document);
        IUIAutomationCondition_Release(id_condition);
    }
    IUIAutomationCondition_Release(type_condition);
    return SUCCEEDED(result);
}

static void destroy_reader(TitleReader *reader) {
    int index;
    for (index = 0; index < MAX_WINDOWS; ++index) release_entry(&reader->entries[index]);
    if (reader->document) IUIAutomationCondition_Release(reader->document);
    if (reader->cache) IUIAutomationCacheRequest_Release(reader->cache);
    if (reader->uia) IUIAutomation_Release(reader->uia);
}

typedef struct RendererSearch { HWND found; } RendererSearch;
static BOOL CALLBACK find_renderer(HWND child, LPARAM parameter) {
    RendererSearch *search = (RendererSearch *)parameter;
    WCHAR name[128];
    if (GetClassNameW(child, name, ARRAYSIZE(name)) && !lstrcmpW(name, L"Chrome_RenderWidgetHostHWND")) {
        search->found = child;
        return FALSE;
    }
    return TRUE;
}

static BOOL read_title(TitleReader *reader, WindowEntry *entry, WCHAR *title) {
    RendererSearch search = {0};
    IUIAutomationElement *document = NULL;
    BSTR name = NULL;
    HRESULT result;
    ULONGLONG now = GetTickCount64();
    title[0] = 0;
    EnumChildWindows(entry->window, find_renderer, (LPARAM)&search);
    if (!search.found) return FALSE;
    if (!entry->root || entry->renderer != search.found || now - entry->refreshed > 3000) {
        IAccessible *accessible = NULL;
        if (entry->root) { IUIAutomationElement_Release(entry->root); entry->root = NULL; }
        /* Request the renderer's standard accessibility object. This activates
         * Chromium's per-window accessibility support without changing the
         * system-wide screen-reader setting or reading conversation contents. */
        if (SUCCEEDED(AccessibleObjectFromWindow(search.found, OBJID_CLIENT,
                                                 &IID_IAccessible, (void **)&accessible))) {
            IAccessible_Release(accessible);
        }
        result = IUIAutomation_ElementFromHandle(reader->uia, search.found, &entry->root);
        entry->renderer = search.found;
        entry->refreshed = now;
        if (FAILED(result) || !entry->root) return FALSE;
    }
    result = IUIAutomationElement_FindFirstBuildCache(entry->root, TreeScope_Subtree,
                              reader->document, reader->cache, &document);
    if (SUCCEEDED(result) && document) {
        result = IUIAutomationElement_get_CachedName(document, &name);
        if (SUCCEEDED(result) && name) normalize_title(title, TITLE_CAP, name);
        if (name) SysFreeString(name);
        IUIAutomationElement_Release(document);
    }
    if (!title[0]) {
        if (entry->root) IUIAutomationElement_Release(entry->root);
        entry->root = NULL;
    }
    return title[0] != 0;
}

static BOOL CALLBACK visit_window(HWND window, LPARAM parameter) {
    TitleReader *reader = (TitleReader *)parameter;
    WindowEntry *entry = NULL;
    int index;
    static WindowInfo info, verified;
    static WindowRule rule;
    static WCHAR title[TITLE_CAP], normalized[TITLE_CAP];
    const WCHAR *status = L"Title temporarily unavailable";
    if (g_stop && WaitForSingleObject(g_stop, 0) == WAIT_OBJECT_0) return FALSE;
    if (!AWN_WindowInfo(window, &info) || (reader->report && !info.chatgpt)) return TRUE;
    ++reader->found;
    info.mode = reader->report ? MODE_AUTO : AWN_GetRule(&info, &rule);
    title[0] = 0;
    if (info.mode == MODE_OFF) status = L"Not managed";
    else if (!reader->apply && !reader->report) status = L"Paused";
    else if (info.mode == MODE_CUSTOM) { copy_text(title, TITLE_CAP, rule.custom); status = L"OK"; }
    else if (IsIconic(window)) status = L"Minimized; refreshes when restored";
    else {
        for (index = 0; index < MAX_WINDOWS; ++index) {
            if (reader->entries[index].window == window && reader->entries[index].pid == info.identity.pid &&
                reader->entries[index].created.dwLowDateTime == info.identity.process_created.dwLowDateTime &&
                reader->entries[index].created.dwHighDateTime == info.identity.process_created.dwHighDateTime) {
                entry = &reader->entries[index]; break;
            }
        }
        if (!entry) {
            for (index = 0; index < MAX_WINDOWS; ++index) {
                if (!reader->entries[index].window) {
                    entry = &reader->entries[index]; entry->window = window;
                    entry->pid = info.identity.pid; entry->created = info.identity.process_created; break;
                }
            }
        }
        if (entry) {
            entry->seen = TRUE;
            if (read_title(reader, entry, title)) { ++reader->readable; status = L"OK"; }
        }
    }
    if (title[0] && reader->apply && lstrcmpW(info.caption, title)) {
        DWORD_PTR result = 0;
        if (!AWN_WindowInfo(window, &verified) || !AWN_SameWindow(&info.identity, &verified.identity) ||
            (rule.identity.tag && rule.identity.tag != verified.identity.tag)) status = L"Window changed; will retry";
        else if (!SendMessageTimeoutW(window, WM_SETTEXT, 0, (LPARAM)title,
                SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT | SMTO_BLOCK, 250, &result) || !result)
            status = GetLastError() == ERROR_ACCESS_DENIED ? L"Access denied" : L"Caption update unavailable";
        else {
            GetWindowTextW(window, info.caption, TITLE_CAP);
            status = lstrcmpW(info.caption, title) ? L"Application did not accept title" : L"OK";
        }
    }
    if (reader->report) {
        normalize_title(normalized, TITLE_CAP, info.caption);
        report_text(reader->report, normalized); report_text(reader->report, L"\t");
        report_text(reader->report, title); report_text(reader->report, L"\t");
        report_text(reader->report, status); report_text(reader->report, L"\r\n");
    }
    copy_text(info.status, ARRAYSIZE(info.status), status);
    if (reader->window_count < MAX_WINDOWS) reader->windows[reader->window_count++] = info;
    return TRUE;
}

static void refresh_titles(TitleReader *reader, BOOL apply) {
    int index;
    reader->found = reader->readable = 0;
    reader->window_count = 0;
    reader->apply = apply;
    for (index = 0; index < MAX_WINDOWS; ++index) reader->entries[index].seen = FALSE;
    EnumWindows(visit_window, (LPARAM)reader);
    for (index = 0; index < MAX_WINDOWS; ++index)
        if (!reader->entries[index].seen) release_entry(&reader->entries[index]);
    if (!reader->report && g_window) {
        AWN_PublishWindows(reader->windows, reader->window_count);
        PostMessageW(g_window, WM_SNAPSHOT, 0, 0);
    }
}

static DWORD WINAPI title_worker(void *unused) {
    TitleReader *reader;
    HRESULT result;
    HANDLE signals[2] = {g_stop, g_refresh};
    DWORD waited;
    BOOL forced = FALSE;
    (void)unused;
    result = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(result)) { PostMessageW(g_window, WM_APP + 3, 0, 0); return 1; }
    reader = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*reader));
    if (!reader || !init_reader(reader)) {
        if (reader) { destroy_reader(reader); HeapFree(GetProcessHeap(), 0, reader); }
        PostMessageW(g_window, WM_APP + 3, 0, 0);
        CoUninitialize(); return 1;
    }
    for (;;) {
        if (WaitForSingleObject(g_stop, 0) == WAIT_OBJECT_0) break;
        refresh_titles(reader, forced || !InterlockedCompareExchange(&g_paused, 0, 0));
        AWN_PruneRules();
        waited = WaitForMultipleObjects(2, signals, FALSE, POLL_MS);
        if (waited == WAIT_OBJECT_0 || waited == WAIT_FAILED) break;
        forced = waited == WAIT_OBJECT_0 + 1;
    }
    destroy_reader(reader);
    HeapFree(GetProcessHeap(), 0, reader);
    CoUninitialize();
    return 0;
}

static BOOL startup_command(WCHAR *command, size_t capacity) {
    static WCHAR path[32768];
    DWORD length = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    if (!length || length >= ARRAYSIZE(path)) return FALSE;
    copy_text(command, capacity, L"\"");
    return append_text(command, capacity, path) && append_text(command, capacity, L"\" --background");
}

static BOOL previous_startup_command(WCHAR *command, size_t capacity) {
    static WCHAR path[32768];
    WCHAR *basename;
    DWORD length = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    if (!length || length >= ARRAYSIZE(path)) return FALSE;
    basename = path + length;
    while (basename > path && basename[-1] != L'\\') --basename;
    if (lstrcmpiW(basename, L"TaskbarTitleManager.exe")) return FALSE;
    *basename = 0;
    copy_text(command, capacity, L"\"");
    return append_text(command, capacity, path) && append_text(command, capacity, L"AutoWindowNaming.exe\" --background");
}

static BOOL startup_enabled(void) {
    HKEY key;
    static WCHAR actual[32770], expected[32770];
    DWORD size = sizeof(actual), type = 0;
    LSTATUS result;
    g_legacy_startup = FALSE;
    if (!startup_command(expected, ARRAYSIZE(expected))) return FALSE;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return FALSE;
    result = RegQueryValueExW(key, RUN_VALUE, NULL, &type, (BYTE *)actual, &size);
    RegCloseKey(key);
    if (result != ERROR_SUCCESS || type != REG_SZ || size < sizeof(WCHAR) ||
        size > sizeof(actual) || size % sizeof(WCHAR) || actual[size / sizeof(WCHAR) - 1] != 0) return FALSE;
    if (!lstrcmpiW(actual, expected)) return TRUE;
    /* Recognize the 1.0 startup command after replacing an older EXE. */
    expected[lstrlenW(expected) - 13] = 0;
    g_legacy_startup = !lstrcmpiW(actual, expected);
    if (!g_legacy_startup && previous_startup_command(expected, ARRAYSIZE(expected))) {
        g_legacy_startup = !lstrcmpiW(actual, expected);
        if (!g_legacy_startup) {
            expected[lstrlenW(expected) - 13] = 0;
            g_legacy_startup = !lstrcmpiW(actual, expected);
        }
    }
    return g_legacy_startup;
}

static void upgrade_startup_registration(void) {
    static WCHAR command[32770];
    HKEY key;
    if (!startup_enabled() || !g_legacy_startup || !startup_command(command, ARRAYSIZE(command))) return;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
    RegSetValueExW(key, RUN_VALUE, 0, REG_SZ, (const BYTE *)command, ((DWORD)lstrlenW(command) + 1) * sizeof(WCHAR));
    RegCloseKey(key);
}

static void toggle_startup(void) {
    HKEY key;
    static WCHAR command[32770];
    LSTATUS result;
    BOOL enabled = startup_enabled();
    if (!startup_command(command, ARRAYSIZE(command))) return;
    if (!enabled && lstrlenW(command) > 260) {
        MessageBoxW(g_window, L"Move the program to a folder with a shorter path, then enable startup again.", APP_NAME, MB_ICONINFORMATION);
        return;
    }
    result = RegCreateKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL);
    if (result == ERROR_SUCCESS) {
        result = enabled ? RegDeleteValueW(key, RUN_VALUE) :
            RegSetValueExW(key, RUN_VALUE, 0, REG_SZ, (const BYTE *)command,
                          ((DWORD)lstrlenW(command) + 1) * sizeof(WCHAR));
        RegCloseKey(key);
    }
    if (result != ERROR_SUCCESS)
        MessageBoxW(g_window, L"Windows could not update the startup setting.", APP_NAME, MB_ICONERROR);
}

static void add_tray(void) {
    memset(&g_tray, 0, sizeof(g_tray));
    g_tray.cbSize = sizeof(g_tray); g_tray.hWnd = g_window; g_tray.uID = 1;
    g_tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_tray.uCallbackMessage = WM_TRAY;
    g_tray.hIcon = LoadIconW(g_instance, MAKEINTRESOURCEW(1));
    if (!g_tray.hIcon) g_tray.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    copy_text(g_tray.szTip, ARRAYSIZE(g_tray.szTip),
              g_paused ? APP_NAME L" (paused)" : APP_NAME L" — taskbar titles");
    Shell_NotifyIconW(NIM_ADD, &g_tray);
}

static void update_tray(void) {
    copy_text(g_tray.szTip, ARRAYSIZE(g_tray.szTip),
              g_paused ? APP_NAME L" (paused)" : APP_NAME L" — taskbar titles");
    g_tray.uFlags = NIF_TIP;
    Shell_NotifyIconW(NIM_MODIFY, &g_tray);
}

static void show_menu(void) {
    HMENU menu = CreatePopupMenu();
    POINT point;
    UINT choice;
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, CMD_MANAGE, L"Manage windows…");
    SetMenuDefaultItem(menu, CMD_MANAGE, FALSE);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, CMD_REFRESH, L"Update titles now");
    AppendMenuW(menu, MF_STRING | (g_paused ? MF_CHECKED : 0), CMD_PAUSE, L"Pause automatic titles");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING | (startup_enabled() ? MF_CHECKED : 0), CMD_STARTUP, L"Start when I sign in");
    AppendMenuW(menu, MF_STRING, CMD_ABOUT, L"About Auto Window Naming");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, CMD_EXIT, L"Exit");
    GetCursorPos(&point);
    SetForegroundWindow(g_window);
    choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                            point.x, point.y, 0, g_window, NULL);
    DestroyMenu(menu);
    PostMessageW(g_window, WM_NULL, 0, 0);
    if (choice) PostMessageW(g_window, WM_COMMAND, choice, 0);
}

static LRESULT CALLBACK app_window(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (g_taskbar_created && message == g_taskbar_created) { add_tray(); return 0; }
    switch (message) {
    case WM_SNAPSHOT: AWN_ManagerRefresh(); return 0;
    case WM_TRAY:
        if (lparam == WM_RBUTTONUP || lparam == WM_CONTEXTMENU) show_menu();
        else if (lparam == WM_LBUTTONDBLCLK) AWN_ShowManager(g_instance, g_window, g_refresh);
        return 0;
    case WM_CONTROL:
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case CMD_MANAGE: AWN_ShowManager(g_instance, g_window, g_refresh); break;
        case CMD_REFRESH: SetEvent(g_refresh); break;
        case CMD_PAUSE:
            InterlockedExchange(&g_paused, message == WM_CONTROL ? 1 : !g_paused);
            update_tray(); break;
        case CMD_RESUME: InterlockedExchange(&g_paused, 0); update_tray(); SetEvent(g_refresh); break;
        case CMD_STARTUP: toggle_startup(); break;
        case CMD_ABOUT:
            MessageBoxW(window, APP_NAME L" " APP_VERSION L"\r\n\r\n"
                L"Custom Windows/taskbar captions and automatic ChatGPT titles.\r\n"
                L"Free software by TechXplored.\r\n\r\n"
                L"Windows 10/11 x64. No additional runtime installation.\r\n"
                L"Choose Manage windows from the tray menu.\r\n"
                L"Window choices and custom titles are saved for your account.\r\n"
                L"No conversation messages or network requests.\r\n\r\n"
                L"An app's own header may display separate text.\r\n\r\n"
                L"https://techxplored.xyz/tools/auto-window-naming.html", APP_NAME, MB_OK); break;
        case CMD_EXIT: DestroyWindow(window); break;
        }
        return 0;
    case WM_APP + 3:
        MessageBoxW(window, L"Windows accessibility could not be initialized. Please restart the utility.", APP_NAME, MB_ICONERROR);
        DestroyWindow(window); return 0;
    case WM_QUERYENDSESSION: return TRUE;
    case WM_ENDSESSION:
        if (wparam) DestroyWindow(window);
        return 0;
    case WM_CLOSE: DestroyWindow(window); return 0;
    case WM_DESTROY:
        AWN_CloseManager();
        SetEvent(g_stop);
        Shell_NotifyIconW(NIM_DELETE, &g_tray);
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static int inspect_or_once(const WCHAR *path, BOOL apply) {
    TitleReader *reader;
    HANDLE file = NULL;
    HRESULT result = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    int code = 0;
    if (FAILED(result)) return 2;
    reader = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*reader));
    if (!reader) { CoUninitialize(); return 2; }
    if (!init_reader(reader)) { code = 2; goto done; }
    if (path) {
        file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE) { code = 3; goto done; }
        reader->report = file;
        report_text(file, L"Current caption\tChat title\tStatus\r\n");
    }
    refresh_titles(reader, apply);
done:
    if (file && file != INVALID_HANDLE_VALUE) CloseHandle(file);
    destroy_reader(reader);
    HeapFree(GetProcessHeap(), 0, reader);
    CoUninitialize();
    return code;
}

void mainCRTStartup(void) {
    WCHAR **arguments;
    int count = 0, code = 0;
    HWND existing;
    HANDLE mutex = NULL;
    MSG message;
    WNDCLASSEXW klass;
    BOOL show_manager = TRUE;
    AWN_InitializeModel();
    arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!arguments) ExitProcess(2);
    if (count > 1) {
        if (!lstrcmpW(arguments[1], L"--inspect") && count == 3) {
            code = inspect_or_once(arguments[2], FALSE); LocalFree(arguments); ExitProcess(code);
        }
        if (!lstrcmpW(arguments[1], L"--once") && count == 2) {
            code = inspect_or_once(NULL, TRUE); LocalFree(arguments); ExitProcess(code);
        }
        existing = FindWindowW(APP_CLASS, NULL);
        if (!lstrcmpW(arguments[1], L"--quit")) code = CMD_EXIT;
        else if (!lstrcmpW(arguments[1], L"--pause")) code = CMD_PAUSE;
        else if (!lstrcmpW(arguments[1], L"--resume")) code = CMD_RESUME;
        else if (!lstrcmpW(arguments[1], L"--refresh")) code = CMD_REFRESH;
        else if (!lstrcmpW(arguments[1], L"--manage")) code = CMD_MANAGE;
        if (code && count == 2 && (code != CMD_MANAGE || existing)) {
            if (existing) PostMessageW(existing, WM_CONTROL, (WPARAM)code, 0);
            LocalFree(arguments); ExitProcess(existing ? 0 : 4);
        }
        if (count == 2 && (!lstrcmpW(arguments[1], L"--background") || !lstrcmpW(arguments[1], L"--manage"))) {
            show_manager = !lstrcmpW(arguments[1], L"--manage");
        } else {
        MessageBoxW(NULL, L"Run without arguments to open Manage windows.\r\n\r\n"
             L"--manage  Open the window manager\r\n"
             L"--background  Run only in the notification area\r\n"
             L"--inspect <report.tsv>  Read titles without changing them\r\n"
             L"--once  Update captions once, then exit\r\n"
             L"--pause | --resume | --refresh | --quit  Control the running utility",
             APP_NAME, MB_OK);
        LocalFree(arguments); ExitProcess(2);
        }
    }
    LocalFree(arguments);
    mutex = CreateMutexW(NULL, TRUE, APP_MUTEX);
    if (!mutex) ExitProcess(2);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        existing = FindWindowW(APP_CLASS, NULL);
        if (existing) PostMessageW(existing, WM_CONTROL, show_manager ? CMD_MANAGE : CMD_REFRESH, 0);
        CloseHandle(mutex); ExitProcess(0);
    }
    g_instance = GetModuleHandleW(NULL);
    g_stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_refresh = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!g_stop || !g_refresh) ExitProcess(2);
    memset(&klass, 0, sizeof(klass));
    klass.cbSize = sizeof(klass); klass.hInstance = g_instance;
    klass.lpfnWndProc = app_window; klass.lpszClassName = APP_CLASS;
    if (!RegisterClassExW(&klass)) ExitProcess(2);
    /* A hidden top-level window receives Explorer restart broadcasts. */
    g_window = CreateWindowExW(WS_EX_TOOLWINDOW, APP_CLASS, APP_NAME, WS_OVERLAPPED,
                              0, 0, 0, 0, NULL, NULL, g_instance, NULL);
    if (!g_window) ExitProcess(2);
    upgrade_startup_registration();
    g_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    add_tray();
    g_worker = CreateThread(NULL, 0, title_worker, NULL, 0, NULL);
    if (!g_worker) { DestroyWindow(g_window); ExitProcess(2); }
    if (show_manager) AWN_ShowManager(g_instance, g_window, g_refresh);
    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        if (!AWN_ManagerMessage(&message)) { TranslateMessage(&message); DispatchMessageW(&message); }
    }
    SetEvent(g_stop);
    /* A stuck accessibility provider cannot keep the utility alive on Exit. */
    WaitForSingleObject(g_worker, 2000);
    CloseHandle(g_worker); CloseHandle(g_stop); CloseHandle(g_refresh);
    ReleaseMutex(mutex); CloseHandle(mutex);
    ExitProcess(0);
}
