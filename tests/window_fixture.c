/* SPDX-License-Identifier: MIT
 * Synthetic accessibility provider for integration tests. Not distributed in
 * the portable download. It never opens or changes a ChatGPT conversation.
 */
#define UNICODE 1
#define _UNICODE
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <uiautomation.h>

static HWND renderer;
static LONG references = 1;
static WCHAR document_name[256] = L"AWN test — Alpha";
static BOOL wrong_id;

static HRESULT STDMETHODCALLTYPE query(IRawElementProviderSimple *self, REFIID iid, void **out) {
    if (!out) return E_POINTER;
    *out = NULL;
    if (IsEqualIID(iid, &IID_IUnknown) || IsEqualIID(iid, &IID_IRawElementProviderSimple)) {
        *out = self;
        InterlockedIncrement(&references);
        return S_OK;
    }
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE add_ref(IRawElementProviderSimple *self) {
    (void)self; return (ULONG)InterlockedIncrement(&references);
}
static ULONG STDMETHODCALLTYPE release(IRawElementProviderSimple *self) {
    (void)self; return (ULONG)InterlockedDecrement(&references);
}
static HRESULT STDMETHODCALLTYPE options(IRawElementProviderSimple *self, enum ProviderOptions *out) {
    (void)self; *out = ProviderOptions_ServerSideProvider; return S_OK;
}
static HRESULT STDMETHODCALLTYPE pattern(IRawElementProviderSimple *self, PATTERNID id, IUnknown **out) {
    (void)self; (void)id; *out = NULL; return S_OK;
}
static HRESULT STDMETHODCALLTYPE property(IRawElementProviderSimple *self, PROPERTYID id, VARIANT *out) {
    (void)self;
    VariantInit(out);
    if (id == UIA_NamePropertyId || id == UIA_AutomationIdPropertyId) {
        out->vt = VT_BSTR;
        out->bstrVal = SysAllocString(id == UIA_NamePropertyId ? document_name :
                                       wrong_id ? L"OtherDocument" : L"RootWebArea");
        return out->bstrVal ? S_OK : E_OUTOFMEMORY;
    }
    if (id == UIA_ControlTypePropertyId) { out->vt = VT_I4; out->lVal = UIA_DocumentControlTypeId; }
    if (id == UIA_IsControlElementPropertyId || id == UIA_IsContentElementPropertyId) {
        out->vt = VT_BOOL; out->boolVal = VARIANT_TRUE;
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE host(IRawElementProviderSimple *self, IRawElementProviderSimple **out) {
    (void)self; return UiaHostProviderFromHwnd(renderer, out);
}
static IRawElementProviderSimpleVtbl provider_vtable = {query, add_ref, release, options, pattern, property, host};
static IRawElementProviderSimple provider = {&provider_vtable};

static LRESULT CALLBACK render_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_GETOBJECT && (LONG)lparam == UiaRootObjectId)
        return UiaReturnRawElementProvider(window, wparam, lparam, &provider);
    return DefWindowProcW(window, message, wparam, lparam);
}
static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_APP + 10) {
        if (wparam == 0) lstrcpyW(document_name, L"AWN test — Alpha");
        if (wparam == 1) lstrcpyW(document_name, L"AWN test — Beta");
        if (wparam == 2) lstrcpyW(document_name, L"  AWN test\r\n\t猫 😀  ");
        if (wparam == 3) document_name[0] = 0;
        return 1;
    }
    if (message == WM_APP + 11) { wrong_id = (BOOL)wparam; return 1; }
    if (message == WM_CLOSE) { DestroyWindow(window); return 0; }
    if (message == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(window, message, wparam, lparam);
}
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR command, int show) {
    WNDCLASSW klass = {0};
    MSG message;
    HWND window, tool;
    (void)previous; (void)command; (void)show;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    klass.hInstance = instance; klass.lpszClassName = L"Chrome_WidgetWin_1"; klass.lpfnWndProc = window_proc;
    RegisterClassW(&klass);
    klass.lpszClassName = L"Chrome_RenderWidgetHostHWND"; klass.lpfnWndProc = render_proc;
    RegisterClassW(&klass);
    window = CreateWindowExW(WS_EX_NOACTIVATE, L"Chrome_WidgetWin_1", L"AWN fixture original",
        WS_OVERLAPPEDWINDOW, -30000, -30000, 400, 180, NULL, NULL, instance, NULL);
    renderer = CreateWindowExW(0, L"Chrome_RenderWidgetHostHWND", L"", WS_CHILD | WS_VISIBLE,
                              0, 0, 300, 100, window, NULL, instance, NULL);
    tool = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"Chrome_WidgetWin_1", L"AWN excluded tool",
        WS_OVERLAPPEDWINDOW, -30000, -30000, 100, 100, NULL, NULL, instance, NULL);
    ShowWindow(window, SW_SHOWNOACTIVATE); ShowWindow(tool, SW_SHOWNOACTIVATE);
    while (GetMessageW(&message, NULL, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
    DestroyWindow(tool);
    UiaDisconnectProvider(&provider);
    CoUninitialize();
    return 0;
}
