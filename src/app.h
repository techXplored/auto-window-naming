/* SPDX-License-Identifier: MIT — Copyright (c) 2026 TechXplored */
#ifndef AWN_APP_H
#define AWN_APP_H
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <stddef.h>

#define APP_NAME L"Taskbar Title Manager"
#define APP_VERSION L"1.1.2"
#define TITLE_CAP 2048
#define CUSTOM_CAP 512
#define MAX_WINDOWS 256
#define SETTINGS_KEY L"Software\\TechXplored\\AutoWindowNaming"
#define WINDOW_TAG L"TechXplored.AutoWindowNaming.WindowIdentity.1"
#define WM_SNAPSHOT (WM_APP + 4)
#define CMD_MANAGE 1007
#define ID_WINDOW_LIST 2001
#define ID_MODE 2002
#define ID_CUSTOM_TITLE 2003
#define ID_APPLY 2004
#define ID_DEFAULT_AUTO 2005
#define ID_FIND_WINDOW 2006
#define ID_RESCAN 2007
#define ID_STOP_WINDOW 2008
#define ID_CLOSE_PANEL 2009
#define ID_SELECTION_LABEL 2010

enum WindowMode { MODE_OFF = 0, MODE_AUTO = 1, MODE_CUSTOM = 2 };
typedef struct WindowIdentity {
    HWND window;
    DWORD pid;
    FILETIME process_created;
    ULONG_PTR tag;
} WindowIdentity;
typedef struct WindowInfo {
    WindowIdentity identity;
    BOOL chatgpt;
    WCHAR app[260];
    WCHAR caption[TITLE_CAP];
    DWORD mode;
    WCHAR status[96];
} WindowInfo;
typedef struct WindowRule {
    WindowIdentity identity;
    DWORD mode;
    WCHAR custom[CUSTOM_CAP];
} WindowRule;

void *memset(void *destination, int value, size_t count);
void *memcpy(void *destination, const void *source, size_t count);
void copy_text(WCHAR *out, size_t capacity, const WCHAR *in);
BOOL append_text(WCHAR *out, size_t capacity, const WCHAR *in);
void normalize_title(WCHAR *out, size_t capacity, const WCHAR *in);

void AWN_InitializeModel(void);
BOOL AWN_WindowInfo(HWND window, WindowInfo *info);
BOOL AWN_SameWindow(const WindowIdentity *left, const WindowIdentity *right);
BOOL AWN_IdentityAlive(const WindowIdentity *identity);
DWORD AWN_GetRule(const WindowInfo *info, WindowRule *rule);
BOOL AWN_SetRule(const WindowInfo *info, DWORD mode, const WCHAR *title);
BOOL AWN_DefaultAutomatic(void);
BOOL AWN_SetDefaultAutomatic(BOOL enabled);
void AWN_PruneRules(void);
void AWN_PublishWindows(const WindowInfo *windows, int count);
int AWN_CopyWindows(WindowInfo *windows, int capacity);
const WCHAR *AWN_ModeName(DWORD mode);

void AWN_ShowManager(HINSTANCE instance, HWND owner, HANDLE refresh);
void AWN_ManagerRefresh(void);
BOOL AWN_ManagerMessage(MSG *message);
void AWN_CloseManager(void);
#endif
