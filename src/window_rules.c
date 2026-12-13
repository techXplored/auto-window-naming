/* SPDX-License-Identifier: MIT — Copyright (c) 2026 TechXplored */
#include "app.h"

typedef struct RuleStore {
    DWORD magic;
    DWORD version;
    DWORD count;
    DWORD record_size;
    WindowRule rules[MAX_WINDOWS];
} RuleStore;
static CRITICAL_SECTION state_lock;
static WindowRule rules[MAX_WINDOWS];
static WindowInfo snapshot[MAX_WINDOWS];
static int snapshot_count;
static BOOL default_automatic = TRUE;
static volatile LONG64 next_tag;
static BOOL stale_storage;

BOOL AWN_SameWindow(const WindowIdentity *left, const WindowIdentity *right) {
    return left->window == right->window && left->pid == right->pid &&
           left->process_created.dwLowDateTime == right->process_created.dwLowDateTime &&
           left->process_created.dwHighDateTime == right->process_created.dwHighDateTime;
}

BOOL AWN_IdentityAlive(const WindowIdentity *identity) {
    DWORD pid = 0;
    FILETIME created, exited, kernel, user;
    HANDLE process;
    BOOL result;
    if (!identity->window || !identity->tag || !IsWindow(identity->window) ||
        (ULONG_PTR)GetPropW(identity->window, WINDOW_TAG) != identity->tag) return FALSE;
    GetWindowThreadProcessId(identity->window, &pid);
    if (pid != identity->pid) return FALSE;
    process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return FALSE;
    result = GetProcessTimes(process, &created, &exited, &kernel, &user) &&
             created.dwLowDateTime == identity->process_created.dwLowDateTime &&
             created.dwHighDateTime == identity->process_created.dwHighDateTime;
    CloseHandle(process);
    return result;
}

BOOL AWN_WindowInfo(HWND window, WindowInfo *info) {
    static WCHAR image[32768]; /* Called by the title worker, never by the GUI. */
    WCHAR class_name[128];
    DWORD length = ARRAYSIZE(image), pid = 0;
    FILETIME exited, kernel, user;
    HANDLE process;
    WCHAR *basename;
    if (!IsWindowVisible(window) || window == GetShellWindow() || window == GetDesktopWindow() ||
        (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) ||
        (GetWindowLongPtrW(window, GWL_STYLE) & WS_CHILD)) return FALSE;
    GetWindowThreadProcessId(window, &pid);
    if (!pid || pid == GetCurrentProcessId()) return FALSE;
    if (GetWindow(window, GW_OWNER) && !(GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_APPWINDOW)) return FALSE;
    memset(info, 0, sizeof(*info));
    if (!GetWindowTextW(window, info->caption, TITLE_CAP)) return FALSE;
    info->identity.window = window;
    info->identity.pid = pid;
    info->identity.tag = (ULONG_PTR)GetPropW(window, WINDOW_TAG);
    process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return FALSE;
    if (!GetProcessTimes(process, &info->identity.process_created, &exited, &kernel, &user) ||
        !QueryFullProcessImageNameW(process, 0, image, &length)) { CloseHandle(process); return FALSE; }
    CloseHandle(process);
    basename = image + length;
    while (basename > image && basename[-1] != L'\\' && basename[-1] != L'/') --basename;
    copy_text(info->app, ARRAYSIZE(info->app), basename);
    info->chatgpt = !lstrcmpiW(basename, L"ChatGPT.exe") &&
        GetClassNameW(window, class_name, ARRAYSIZE(class_name)) && !lstrcmpW(class_name, L"Chrome_WidgetWin_1");
    return TRUE;
}

static BOOL save_locked(void) {
    static RuleStore storage;
    HKEY key;
    DWORD automatic = default_automatic ? 1 : 0, index;
    BOOL result;
    memset(&storage, 0, sizeof(storage));
    storage.magic = 0x314e5741; storage.version = 1; storage.record_size = sizeof(WindowRule);
    for (index = 0; index < MAX_WINDOWS; ++index)
        if (rules[index].identity.window) storage.rules[storage.count++] = rules[index];
    if (RegCreateKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL) != ERROR_SUCCESS) return FALSE;
    result = RegSetValueExW(key, L"AutomaticChatGPT", 0, REG_DWORD, (const BYTE *)&automatic, sizeof(automatic)) == ERROR_SUCCESS;
    result = RegSetValueExW(key, L"WindowRules", 0, REG_BINARY, (const BYTE *)&storage,
        (DWORD)(offsetof(RuleStore, rules) + storage.count * sizeof(WindowRule))) == ERROR_SUCCESS && result;
    RegCloseKey(key);
    return result;
}

void AWN_InitializeModel(void) {
    static RuleStore storage;
    HKEY key;
    LARGE_INTEGER counter;
    DWORD automatic = 1, size = sizeof(automatic), type = 0, index, count = 0;
    InitializeCriticalSection(&state_lock);
    QueryPerformanceCounter(&counter);
    next_tag = counter.QuadPart ^ ((LONG64)GetCurrentProcessId() << 32);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return;
    if (RegQueryValueExW(key, L"AutomaticChatGPT", NULL, &type, (BYTE *)&automatic, &size) == ERROR_SUCCESS &&
        type == REG_DWORD && size == sizeof(automatic)) default_automatic = automatic != 0;
    size = sizeof(storage);
    if (RegQueryValueExW(key, L"WindowRules", NULL, &type, (BYTE *)&storage, &size) == ERROR_SUCCESS &&
        type == REG_BINARY && size >= offsetof(RuleStore, rules) && storage.magic == 0x314e5741 &&
        storage.version == 1 && storage.record_size == sizeof(WindowRule) && storage.count <= MAX_WINDOWS &&
        size == offsetof(RuleStore, rules) + storage.count * sizeof(WindowRule)) {
        for (index = 0; index < storage.count; ++index) {
            WindowRule *rule = &storage.rules[index];
            if (rule->mode > MODE_CUSTOM || rule->custom[CUSTOM_CAP - 1] ||
                (rule->mode == MODE_CUSTOM && !rule->custom[0]) || !AWN_IdentityAlive(&rule->identity)) continue;
            rules[count++] = *rule;
        }
    }
    RegCloseKey(key);
    stale_storage = count != storage.count;
}

DWORD AWN_GetRule(const WindowInfo *info, WindowRule *rule) {
    int index;
    memset(rule, 0, sizeof(*rule));
    EnterCriticalSection(&state_lock);
    rule->mode = info->chatgpt && default_automatic ? MODE_AUTO : MODE_OFF;
    for (index = 0; index < MAX_WINDOWS; ++index) {
        if (rules[index].identity.tag && rules[index].identity.tag == info->identity.tag &&
            AWN_SameWindow(&rules[index].identity, &info->identity)) { *rule = rules[index]; break; }
    }
    LeaveCriticalSection(&state_lock);
    if (!info->chatgpt && rule->mode == MODE_AUTO) rule->mode = MODE_OFF;
    return rule->mode;
}

void AWN_PruneRules(void) {
    int index;
    BOOL changed;
    EnterCriticalSection(&state_lock);
    changed = stale_storage; stale_storage = FALSE;
    for (index = 0; index < MAX_WINDOWS; ++index) {
        if (rules[index].identity.window && !AWN_IdentityAlive(&rules[index].identity)) {
            memset(&rules[index], 0, sizeof(rules[index])); changed = TRUE;
        }
    }
    if (changed) save_locked();
    LeaveCriticalSection(&state_lock);
}

BOOL AWN_SetRule(const WindowInfo *info, DWORD mode, const WCHAR *title) {
    WindowIdentity identity = info->identity;
    DWORD pid = 0;
    FILETIME created, exited, kernel, user;
    HANDLE process;
    int index, available = -1;
    BOOL saved;
    WindowRule previous;
    if (mode > MODE_CUSTOM || (mode == MODE_AUTO && !info->chatgpt) ||
        (mode == MODE_CUSTOM && (!title || !title[0]))) return FALSE;
    GetWindowThreadProcessId(identity.window, &pid);
    if (pid != identity.pid || !IsWindow(identity.window)) return FALSE;
    process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return FALSE;
    saved = GetProcessTimes(process, &created, &exited, &kernel, &user) &&
        created.dwLowDateTime == identity.process_created.dwLowDateTime &&
        created.dwHighDateTime == identity.process_created.dwHighDateTime;
    CloseHandle(process);
    if (!saved) return FALSE;
    if (identity.tag && !AWN_IdentityAlive(&identity)) return FALSE;
    identity.tag = (ULONG_PTR)GetPropW(identity.window, WINDOW_TAG);
    if (!identity.tag) {
        identity.tag = (ULONG_PTR)InterlockedIncrement64(&next_tag);
        if (!identity.tag) identity.tag = (ULONG_PTR)InterlockedIncrement64(&next_tag);
        /* An integer identity tag outlives utility restarts, but not the target
         * window. It prevents old choices from binding to a recycled HWND. */
        if (!SetPropW(identity.window, WINDOW_TAG, (HANDLE)identity.tag)) return FALSE;
    }
    AWN_PruneRules();
    EnterCriticalSection(&state_lock);
    for (index = 0; index < MAX_WINDOWS; ++index) {
        if (AWN_SameWindow(&rules[index].identity, &identity)) { available = index; break; }
        if (!rules[index].identity.window && available < 0) available = index;
    }
    if (available < 0) { LeaveCriticalSection(&state_lock); return FALSE; }
    previous = rules[available];
    memset(&rules[available], 0, sizeof(rules[available]));
    rules[available].identity = identity;
    rules[available].mode = mode;
    copy_text(rules[available].custom, CUSTOM_CAP, title);
    saved = save_locked();
    if (!saved) rules[available] = previous;
    LeaveCriticalSection(&state_lock);
    return saved;
}

BOOL AWN_DefaultAutomatic(void) {
    BOOL result;
    EnterCriticalSection(&state_lock); result = default_automatic; LeaveCriticalSection(&state_lock);
    return result;
}
BOOL AWN_SetDefaultAutomatic(BOOL enabled) {
    BOOL result;
    EnterCriticalSection(&state_lock); default_automatic = enabled; result = save_locked(); LeaveCriticalSection(&state_lock);
    return result;
}
void AWN_PublishWindows(const WindowInfo *windows, int count) {
    if (count > MAX_WINDOWS) count = MAX_WINDOWS;
    EnterCriticalSection(&state_lock);
    memcpy(snapshot, windows, (size_t)count * sizeof(WindowInfo)); snapshot_count = count;
    LeaveCriticalSection(&state_lock);
}
int AWN_CopyWindows(WindowInfo *windows, int capacity) {
    int count;
    EnterCriticalSection(&state_lock);
    count = snapshot_count < capacity ? snapshot_count : capacity;
    memcpy(windows, snapshot, (size_t)count * sizeof(WindowInfo));
    LeaveCriticalSection(&state_lock);
    return count;
}
const WCHAR *AWN_ModeName(DWORD mode) {
    return mode == MODE_AUTO ? L"Automatic chat title" : mode == MODE_CUSTOM ? L"Custom title" : L"Leave unchanged";
}
