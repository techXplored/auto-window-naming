/* SPDX-License-Identifier: MIT — Copyright (c) 2026 TechXplored */
#include "app.h"
#include <commctrl.h>

#define PANEL_CLASS L"TechXplored.AutoWindowNaming.Manager.1"
static HWND panel, list, mode_box, custom_edit, automatic_check, find_edit;
static HWND heading, subtitle, mode_label, custom_label, selection_label, message_label, count_label;
static HWND apply_button, stop_button, close_button, rescan_button;
static HFONT normal_font, heading_font;
static HBRUSH background;
static HANDLE refresh_event;
static WindowInfo shown[MAX_WINDOWS], incoming[MAX_WINDOWS];
static int shown_count;
static WindowIdentity selected;
static BOOL rebuilding;
static int dpi = 96;
static WCHAR last_query[128];
static int sort_column = -1;
static BOOL sort_descending;

static int scaled(int value) { return MulDiv(value, dpi, 96); }
static HWND control(HWND parent, const WCHAR *klass, const WCHAR *text, DWORD style, int id) {
    HWND result = CreateWindowExW(!lstrcmpW(klass, L"EDIT") ? WS_EX_CLIENTEDGE : 0,
        klass, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, parent, (HMENU)(INT_PTR)id,
        (HINSTANCE)GetWindowLongPtrW(parent, GWLP_HINSTANCE), NULL);
    SendMessageW(result, WM_SETFONT, (WPARAM)normal_font, TRUE);
    return result;
}
static void place(HWND child, int x, int y, int width, int height) {
    MoveWindow(child, scaled(x), scaled(y), scaled(width), scaled(height), TRUE);
}
static void layout(void) {
    RECT area;
    int width, height, bottom, list_height, custom_width;
    if (!panel || !list) return;
    GetClientRect(panel, &area);
    width = MulDiv(area.right, 96, dpi); height = MulDiv(area.bottom, 96, dpi);
    list_height = height - 342; if (list_height < 100) list_height = 100;
    bottom = 140 + list_height;
    place(heading, 22, 17, width - 44, 34);
    place(subtitle, 22, 58, width - 44, 35);
    place(automatic_check, 22, 102, width - 348, 27);
    place(find_edit, width - 310, 102, 190, 27);
    place(rescan_button, width - 108, 102, 86, 27);
    place(list, 22, 140, width - 44, list_height);
    place(selection_label, 22, bottom + 12, width - 44, 24);
    place(mode_label, 22, bottom + 44, 218, 20);
    place(custom_label, 260, bottom + 44, width - 282, 20);
    place(mode_box, 22, bottom + 66, 218, 180);
    custom_width = width - 282; if (custom_width < 100) custom_width = 100;
    place(custom_edit, 260, bottom + 66, custom_width, 28);
    place(message_label, 22, bottom + 104, width - 44, 36);
    place(count_label, 22, height - 43, width - 406, 22);
    place(stop_button, width - 376, height - 48, 142, 32);
    place(apply_button, width - 222, height - 48, 94, 32);
    place(close_button, width - 116, height - 48, 94, 32);
    ListView_SetColumnWidth(list, 0, scaled(width - 44 - 145 - 175 - 190 - 8));
    ListView_SetColumnWidth(list, 1, scaled(145));
    ListView_SetColumnWidth(list, 2, scaled(175));
    ListView_SetColumnWidth(list, 3, scaled(190));
}
static void create_fonts(void) {
    HFONT previous = normal_font, previous_heading = heading_font;
    LOGFONTW font;
    HWND child;
    memset(&font, 0, sizeof(font));
    font.lfHeight = -MulDiv(10, dpi, 72); font.lfWeight = FW_NORMAL;
    copy_text(font.lfFaceName, ARRAYSIZE(font.lfFaceName), L"Segoe UI");
    normal_font = CreateFontIndirectW(&font);
    font.lfHeight = -MulDiv(20, dpi, 72); font.lfWeight = FW_SEMIBOLD;
    heading_font = CreateFontIndirectW(&font);
    for (child = GetWindow(panel, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        SendMessageW(child, WM_SETFONT, (WPARAM)normal_font, TRUE);
    if (heading) SendMessageW(heading, WM_SETFONT, (WPARAM)heading_font, TRUE);
    if (previous) DeleteObject(previous);
    if (previous_heading) DeleteObject(previous_heading);
}
static int selected_index(void) {
    int index;
    for (index = 0; index < shown_count; ++index)
        if (AWN_SameWindow(&shown[index].identity, &selected)) return index;
    return -1;
}
static DWORD selected_mode(void) {
    LRESULT index = SendMessageW(mode_box, CB_GETCURSEL, 0, 0);
    return index == CB_ERR ? MODE_OFF : (DWORD)SendMessageW(mode_box, CB_GETITEMDATA, (WPARAM)index, 0);
}
static void editor_enabled(void) {
    int index = selected_index();
    BOOL custom = index >= 0 && selected_mode() == MODE_CUSTOM;
    EnableWindow(mode_box, index >= 0); EnableWindow(custom_edit, custom);
    EnableWindow(apply_button, index >= 0); EnableWindow(stop_button, index >= 0);
}
static void update_selection_label(int index) {
    static WCHAR caption[TITLE_CAP + 40];
    if (index < 0) { SetWindowTextW(selection_label, L"Select an open window to manage its title."); return; }
    copy_text(caption, ARRAYSIZE(caption), L"Selected: ");
    append_text(caption, ARRAYSIZE(caption), shown[index].caption);
    SetWindowTextW(selection_label, caption);
}
static void load_editor(void) {
    int index = selected_index(), choice;
    WindowRule rule;
    SendMessageW(mode_box, CB_RESETCONTENT, 0, 0);
    choice = (int)SendMessageW(mode_box, CB_ADDSTRING, 0, (LPARAM)L"Leave unchanged");
    SendMessageW(mode_box, CB_SETITEMDATA, choice, MODE_OFF);
    if (index < 0) {
        update_selection_label(-1);
        SetWindowTextW(custom_edit, L""); SendMessageW(mode_box, CB_SETCURSEL, 0, 0);
    } else {
        AWN_GetRule(&shown[index], &rule);
        if (shown[index].chatgpt) {
            choice = (int)SendMessageW(mode_box, CB_ADDSTRING, 0, (LPARAM)L"Automatic chat title");
            SendMessageW(mode_box, CB_SETITEMDATA, choice, MODE_AUTO);
        }
        choice = (int)SendMessageW(mode_box, CB_ADDSTRING, 0, (LPARAM)L"Custom title");
        SendMessageW(mode_box, CB_SETITEMDATA, choice, MODE_CUSTOM);
        choice = rule.mode == MODE_OFF ? 0 : rule.mode == MODE_AUTO ? 1 : shown[index].chatgpt ? 2 : 1;
        SendMessageW(mode_box, CB_SETCURSEL, choice, 0);
        SetWindowTextW(custom_edit, rule.custom);
        update_selection_label(index);
    }
    editor_enabled();
}
static BOOL contains(const WCHAR *text, const WCHAR *query) {
    int length = lstrlenW(query), remaining = lstrlenW(text);
    if (!length) return TRUE;
    for (; remaining >= length; ++text, --remaining)
        if (CompareStringOrdinal(text, length, query, length, TRUE) == CSTR_EQUAL) return TRUE;
    return FALSE;
}
static void append_number(WCHAR *text, size_t capacity, unsigned int number) {
    WCHAR digits[16], ordered[16];
    int count = 0, index;
    do { digits[count++] = (WCHAR)(L'0' + number % 10); number /= 10; } while (number && count < 15);
    for (index = 0; index < count; ++index) ordered[index] = digits[count - index - 1];
    ordered[count] = 0;
    append_text(text, capacity, ordered);
}
static const WCHAR *sort_text(const WindowInfo *window, int column) {
    switch (column) {
    case 1: return window->app;
    case 2: return AWN_ModeName(window->mode);
    case 3: return window->status;
    default: return window->caption;
    }
}
static int compare_text(const WCHAR *left, const WCHAR *right) {
    int result = CompareStringOrdinal(left, -1, right, -1, TRUE);
    return result ? result - CSTR_EQUAL : 0;
}
static int compare_windows(const WindowInfo *left, const WindowInfo *right) {
    int result = compare_text(sort_text(left, sort_column), sort_text(right, sort_column));
    if (!result) result = compare_text(left->caption, right->caption);
    if (!result) result = compare_text(left->app, right->app);
    if (!result && left->identity.pid != right->identity.pid)
        result = left->identity.pid < right->identity.pid ? -1 : 1;
    if (!result && left->identity.window != right->identity.window)
        result = (ULONG_PTR)left->identity.window < (ULONG_PTR)right->identity.window ? -1 : 1;
    return sort_descending ? -result : result;
}
static void update_sort_arrows(void) {
    HWND header = ListView_GetHeader(list);
    HDITEMW item;
    int column;
    for (column = 0; column < 4; ++column) {
        memset(&item, 0, sizeof(item)); item.mask = HDI_FORMAT;
        if (!Header_GetItem(header, column, &item)) continue;
        item.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
        if (column == sort_column) item.fmt |= sort_descending ? HDF_SORTDOWN : HDF_SORTUP;
        Header_SetItem(header, column, &item);
    }
}
void AWN_ManagerRefresh(void) {
    static WCHAR query[128], count_text[128];
    int order[MAX_WINDOWS];
    int count, index, position, value, source_index, old_count, selected_row = -1, managed = 0;
    BOOL structural = FALSE;
    LVITEMW item;
    if (!panel || !IsWindowVisible(panel)) return;
    AWN_PruneRules();
    count = AWN_CopyWindows(incoming, MAX_WINDOWS);
    for (index = 0; index < count; ++index) order[index] = index;
    if (sort_column >= 0) {
        /* Move indices rather than the large caption records. Deterministic
         * ties keep equal rows from jumping when desktop z-order changes. */
        for (index = 1; index < count; ++index) {
            value = order[index]; position = index;
            while (position > 0 && compare_windows(&incoming[value], &incoming[order[position - 1]]) < 0) {
                order[position] = order[position - 1]; --position;
            }
            order[position] = value;
        }
    }
    GetWindowTextW(find_edit, query, ARRAYSIZE(query));
    if (lstrcmpW(query, last_query)) {
        memset(&selected, 0, sizeof(selected)); load_editor();
        copy_text(last_query, ARRAYSIZE(last_query), query);
    }
    old_count = shown_count; shown_count = 0;
    for (index = 0; index < count; ++index) {
        source_index = order[index];
        if (!contains(incoming[source_index].caption, query) && !contains(incoming[source_index].app, query) &&
            !AWN_SameWindow(&incoming[source_index].identity, &selected)) continue;
        if (shown_count >= old_count || !AWN_SameWindow(&shown[shown_count].identity, &incoming[source_index].identity)) structural = TRUE;
        shown[shown_count++] = incoming[source_index];
    }
    if (old_count != shown_count) structural = TRUE;
    rebuilding = TRUE;
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    if (structural) ListView_DeleteAllItems(list);
    for (index = 0; index < shown_count; ++index) {
        if (structural) {
            memset(&item, 0, sizeof(item)); item.mask = LVIF_TEXT; item.iItem = index; item.pszText = shown[index].caption;
            ListView_InsertItem(list, &item);
        } else ListView_SetItemText(list, index, 0, shown[index].caption);
        ListView_SetItemText(list, index, 1, shown[index].app);
        ListView_SetItemText(list, index, 2, (WCHAR *)AWN_ModeName(shown[index].mode));
        ListView_SetItemText(list, index, 3, shown[index].status);
        if (shown[index].mode != MODE_OFF) ++managed;
        if (AWN_SameWindow(&shown[index].identity, &selected)) selected_row = index;
    }
    if (structural && selected_row >= 0) {
        ListView_SetItemState(list, selected_row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(list, selected_row, FALSE);
    }
    SendMessageW(list, WM_SETREDRAW, TRUE, 0); InvalidateRect(list, NULL, TRUE);
    rebuilding = FALSE;
    if (selected_row < 0 && selected.window) { memset(&selected, 0, sizeof(selected)); load_editor(); }
    else if (selected_row >= 0) update_selection_label(selected_row);
    copy_text(count_text, ARRAYSIZE(count_text), L""); append_number(count_text, ARRAYSIZE(count_text), (unsigned int)shown_count);
    append_text(count_text, ARRAYSIZE(count_text), L" shown · "); append_number(count_text, ARRAYSIZE(count_text), (unsigned int)managed);
    append_text(count_text, ARRAYSIZE(count_text), L" managed"); SetWindowTextW(count_label, count_text);
}
static void apply_selected(BOOL stop) {
    static WCHAR custom[CUSTOM_CAP], normalized[CUSTOM_CAP];
    int index = selected_index();
    DWORD mode = stop ? MODE_OFF : selected_mode();
    if (index < 0) return;
    GetWindowTextW(custom_edit, custom, CUSTOM_CAP);
    normalize_title(normalized, CUSTOM_CAP, custom);
    if (mode == MODE_CUSTOM && !normalized[0]) {
        SetWindowTextW(message_label, L"Enter a custom title before applying it."); SetFocus(custom_edit); return;
    }
    if (!AWN_SetRule(&shown[index], mode, normalized)) {
        SetWindowTextW(message_label, L"Could not save this choice. Check that the window is still open and uses the same permission level.");
        return;
    }
    selected.tag = (ULONG_PTR)GetPropW(selected.window, WINDOW_TAG);
    if (stop) {
        SendMessageW(mode_box, CB_SETCURSEL, 0, 0); editor_enabled();
        SetWindowTextW(message_label, L"Stopped renaming this window. Its current caption stays until the application changes it.");
    } else SetWindowTextW(message_label, L"Saved. This choice follows the selected open window, including across utility restarts.");
    SetEvent(refresh_event);
}
static LRESULT CALLBACK panel_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_CREATE: {
        LVCOLUMNW column;
        int index;
        static WCHAR *columns[] = {L"Taskbar / Alt+Tab title", L"Application", L"Naming mode", L"Status"};
        panel = window; dpi = (int)GetDpiForWindow(window); if (!dpi) dpi = 96;
        background = CreateSolidBrush(RGB(247, 249, 252)); create_fonts();
        heading = control(window, L"STATIC", L"Manage windows", SS_NOPREFIX, 0);
        SendMessageW(heading, WM_SETFONT, (WPARAM)heading_font, TRUE);
        subtitle = control(window, L"STATIC", L"Choose a window and customize its taskbar title. ChatGPT can follow its active chat automatically.", SS_NOPREFIX, 0);
        automatic_check = control(window, L"BUTTON", L"Automatic ChatGPT titles by default", BS_AUTOCHECKBOX | WS_TABSTOP, ID_DEFAULT_AUTO);
        SendMessageW(automatic_check, BM_SETCHECK, AWN_DefaultAutomatic() ? BST_CHECKED : BST_UNCHECKED, 0);
        find_edit = control(window, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, ID_FIND_WINDOW);
        SendMessageW(find_edit, EM_SETLIMITTEXT, 127, 0);
        SendMessageW(find_edit, EM_SETCUEBANNER, FALSE, (LPARAM)L"Find a window or app");
        rescan_button = control(window, L"BUTTON", L"Refresh", BS_PUSHBUTTON | WS_TABSTOP, ID_RESCAN);
        list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"Open windows", WS_CHILD | WS_VISIBLE | WS_TABSTOP |
            LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, 0, 0, 0, 0, window, (HMENU)ID_WINDOW_LIST,
            (HINSTANCE)GetWindowLongPtrW(window, GWLP_HINSTANCE), NULL);
        SendMessageW(list, WM_SETFONT, (WPARAM)normal_font, TRUE);
        ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
        for (index = 0; index < 4; ++index) {
            memset(&column, 0, sizeof(column)); column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
            column.pszText = columns[index]; column.cx = scaled(180); column.iSubItem = index;
            ListView_InsertColumn(list, index, &column);
        }
        selection_label = control(window, L"STATIC", L"Select an open window to manage its title.", SS_NOPREFIX | SS_ENDELLIPSIS, ID_SELECTION_LABEL);
        mode_label = control(window, L"STATIC", L"Naming mode", SS_NOPREFIX, 0);
        mode_box = control(window, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, ID_MODE);
        custom_label = control(window, L"STATIC", L"Custom taskbar title", SS_NOPREFIX, 0);
        custom_edit = control(window, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, ID_CUSTOM_TITLE);
        SendMessageW(custom_edit, EM_SETLIMITTEXT, CUSTOM_CAP - 1, 0);
        message_label = control(window, L"STATIC", L"Other applications stay unchanged until you assign a custom title.", SS_NOPREFIX, 0);
        count_label = control(window, L"STATIC", L"Loading open windows…", SS_NOPREFIX, 0);
        stop_button = control(window, L"BUTTON", L"Stop renaming", BS_PUSHBUTTON | WS_TABSTOP, ID_STOP_WINDOW);
        apply_button = control(window, L"BUTTON", L"Apply", BS_DEFPUSHBUTTON | WS_TABSTOP, ID_APPLY);
        close_button = control(window, L"BUTTON", L"Close", BS_PUSHBUTTON | WS_TABSTOP, ID_CLOSE_PANEL);
        load_editor(); layout(); return 0;
    }
    case WM_SIZE: layout(); return 0;
    case WM_DPICHANGED: {
        RECT *suggested = (RECT *)lparam; dpi = HIWORD(wparam); create_fonts();
        SetWindowPos(window, NULL, suggested->left, suggested->top, suggested->right - suggested->left,
                     suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE); layout(); return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO *limits = (MINMAXINFO *)lparam;
        MONITORINFO monitor;
        monitor.cbSize = sizeof(monitor);
        limits->ptMinTrackSize.x = scaled(820); limits->ptMinTrackSize.y = scaled(590);
        if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
            if (limits->ptMinTrackSize.x > monitor.rcWork.right - monitor.rcWork.left - 20)
                limits->ptMinTrackSize.x = monitor.rcWork.right - monitor.rcWork.left - 20;
            if (limits->ptMinTrackSize.y > monitor.rcWork.bottom - monitor.rcWork.top - 20)
                limits->ptMinTrackSize.y = monitor.rcWork.bottom - monitor.rcWork.top - 20;
        }
        return 0;
    }
    case WM_NOTIFY: {
        NMHDR *notification = (NMHDR *)lparam;
        if (notification->idFrom == ID_WINDOW_LIST && notification->code == LVN_COLUMNCLICK) {
            int column = ((NMLISTVIEW *)lparam)->iSubItem;
            if (column >= 0 && column < 4) {
                sort_descending = sort_column == column ? !sort_descending : FALSE;
                sort_column = column; update_sort_arrows(); AWN_ManagerRefresh();
            }
            return 0;
        }
        if (notification->idFrom == ID_WINDOW_LIST && notification->code == LVN_ITEMCHANGED && !rebuilding) {
            int index = ListView_GetNextItem(list, -1, LVNI_SELECTED);
            if (index >= 0 && index < shown_count && !AWN_SameWindow(&selected, &shown[index].identity)) {
                selected = shown[index].identity; load_editor();
                SetWindowTextW(message_label, L"Choose a naming mode, then select Apply.");
            }
        }
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case ID_FIND_WINDOW: if (HIWORD(wparam) == EN_CHANGE) AWN_ManagerRefresh(); break;
        case ID_MODE: if (HIWORD(wparam) == CBN_SELCHANGE) editor_enabled(); break;
        case ID_APPLY: case IDOK: apply_selected(FALSE); break;
        case ID_STOP_WINDOW: apply_selected(TRUE); break;
        case ID_RESCAN: SetEvent(refresh_event); break;
        case ID_DEFAULT_AUTO:
            if (!AWN_SetDefaultAutomatic(SendMessageW(automatic_check, BM_GETCHECK, 0, 0) == BST_CHECKED))
                SetWindowTextW(message_label, L"The default changed for this session, but Windows could not save it.");
            else SetWindowTextW(message_label, L"Default saved. Existing per-window choices are kept.");
            load_editor();
            SetEvent(refresh_event); break;
        case ID_CLOSE_PANEL: case IDCANCEL: ShowWindow(window, SW_HIDE); break;
        }
        return 0;
    case WM_CTLCOLORSTATIC:
        SetTextColor((HDC)wparam, RGB(42, 57, 75)); SetBkColor((HDC)wparam, RGB(247, 249, 252));
        return (LRESULT)background;
    case WM_ERASEBKGND: {
        RECT area; GetClientRect(window, &area); FillRect((HDC)wparam, &area, background); return 1;
    }
    case WM_CLOSE: ShowWindow(window, SW_HIDE); return 0;
    case WM_DESTROY: panel = NULL; return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}
void AWN_ShowManager(HINSTANCE instance, HWND owner, HANDLE refresh) {
    WNDCLASSEXW klass;
    INITCOMMONCONTROLSEX controls;
    RECT work;
    int width, height;
    (void)owner;
    refresh_event = refresh;
    if (!panel) {
        controls.dwSize = sizeof(controls); controls.dwICC = ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES;
        InitCommonControlsEx(&controls);
        memset(&klass, 0, sizeof(klass)); klass.cbSize = sizeof(klass); klass.hInstance = instance;
        klass.lpfnWndProc = panel_proc; klass.lpszClassName = PANEL_CLASS;
        klass.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1)); klass.hCursor = LoadCursorW(NULL, IDC_ARROW);
        RegisterClassExW(&klass);
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        dpi = (int)GetDpiForSystem(); if (!dpi) dpi = 96;
        width = scaled(1060); height = scaled(720);
        if (width > work.right - work.left - 40) width = work.right - work.left - 40;
        if (height > work.bottom - work.top - 40) height = work.bottom - work.top - 40;
        CreateWindowExW(WS_EX_CONTROLPARENT, PANEL_CLASS, L"Manage windows — " APP_NAME,
            WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, work.left + (work.right - work.left - width) / 2,
            work.top + (work.bottom - work.top - height) / 2, width, height, NULL, NULL, instance, NULL);
    }
    if (panel) {
        ShowWindow(panel, SW_RESTORE); SetForegroundWindow(panel); AWN_ManagerRefresh(); SetEvent(refresh_event);
    }
}
BOOL AWN_ManagerMessage(MSG *message) { return panel && IsWindowVisible(panel) && IsDialogMessageW(panel, message); }
void AWN_CloseManager(void) {
    if (panel) DestroyWindow(panel);
    if (normal_font) { DeleteObject(normal_font); normal_font = NULL; }
    if (heading_font) { DeleteObject(heading_font); heading_font = NULL; }
    if (background) { DeleteObject(background); background = NULL; }
}
