import ctypes as C
from ctypes import wintypes as W
import json
import os
from pathlib import Path
import shutil
import subprocess
import time
import winreg

source = Path(__file__).resolve().parents[1]
root = source / 'build/test-results'
root.mkdir(parents=True, exist_ok=True)
compiler = Path(os.environ['LLVM_MINGW']) / 'bin/x86_64-w64-mingw32-clang.exe'
test_dir = source / 'build/test-fixture'
test_dir.mkdir(exist_ok=True)
fixture = test_dir / 'ChatGPT.exe'
other_fixture = test_dir / 'OtherApp.exe'
exe = source / 'build/TaskbarTitleManager.exe'
subprocess.run([str(compiler), '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror', '-municode', '-mwindows',
                str(source / 'tests/window_fixture.c'), '-o', str(fixture),
                '-luiautomationcore', '-lole32', '-loleaut32', '-luuid'], check=True)
shutil.copy2(fixture, other_fixture)

user = C.WinDLL('user32', use_last_error=True)
kernel = C.WinDLL('kernel32', use_last_error=True)
user.SetThreadDpiAwarenessContext.argtypes = [W.HANDLE]
user.SetThreadDpiAwarenessContext.restype = W.HANDLE
# Native column widths are physical pixels; use the same coordinate context
# as the per-monitor-aware application when clicking its header controls.
assert user.SetThreadDpiAwarenessContext(C.c_void_p(-4))
callback_type = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
user.EnumWindows.argtypes = [callback_type, W.LPARAM]
user.GetWindowThreadProcessId.argtypes = [W.HWND, C.POINTER(W.DWORD)]
user.GetWindowTextW.argtypes = [W.HWND, W.LPWSTR, C.c_int]
user.SetWindowTextW.argtypes = [W.HWND, W.LPCWSTR]
user.SendMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
user.SendMessageW.restype = W.LPARAM
user.ShowWindow.argtypes = [W.HWND, C.c_int]
user.PostMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
user.FindWindowW.argtypes = [W.LPCWSTR, W.LPCWSTR]
user.FindWindowW.restype = W.HWND
user.SystemParametersInfoW.argtypes = [W.UINT, W.UINT, C.c_void_p, W.UINT]
user.GetDlgItem.argtypes = [W.HWND, C.c_int]
user.GetDlgItem.restype = W.HWND
user.IsWindowVisible.argtypes = [W.HWND]
user.RemovePropW.argtypes = [W.HWND, W.LPCWSTR]
user.RemovePropW.restype = W.HANDLE
user.GetClientRect.argtypes = [W.HWND, C.POINTER(W.RECT)]
kernel.GetProcessHandleCount.argtypes = [W.HANDLE, C.POINTER(W.DWORD)]
kernel.VirtualAllocEx.argtypes = [W.HANDLE, C.c_void_p, C.c_size_t, W.DWORD, W.DWORD]
kernel.VirtualAllocEx.restype = C.c_void_p
kernel.WriteProcessMemory.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.POINTER(C.c_size_t)]
kernel.ReadProcessMemory.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.POINTER(C.c_size_t)]
kernel.VirtualFreeEx.argtypes = [W.HANDLE, C.c_void_p, C.c_size_t, W.DWORD]

checks = []
processes = []
watcher = None
success = False
running_window = user.FindWindowW('TechXplored.AutoWindowNaming.1', None)
assert not running_window, 'An existing C watcher must be stopped before integration tests'

def caption(window):
    text = C.create_unicode_buffer(2048)
    user.SendMessageW(window, 0x000D, len(text), C.cast(text, C.c_void_p).value)
    return text.value

def set_text(window, value):
    text = C.create_unicode_buffer(value)
    assert user.SendMessageW(window, 0x000C, 0, C.cast(text, C.c_void_p).value)

def windows(pid):
    found = []
    @callback_type
    def visit(window, parameter):
        process = W.DWORD()
        user.GetWindowThreadProcessId(window, C.byref(process))
        if process.value == pid:
            found.append(window)
        return True
    user.EnumWindows(visit, 0)
    return found

def eventually(name, condition, timeout=10):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if condition():
            checks.append({'check': name, 'passed': True})
            print('PASS:', name, flush=True)
            return
        time.sleep(.1)
    raise AssertionError(name)

def command(flag):
    completed = subprocess.run([str(exe), flag], timeout=5)
    assert completed.returncode == 0, flag

def panel_window():
    return user.FindWindowW('TechXplored.AutoWindowNaming.Manager.1', None)

def panel_control(identifier):
    control = user.GetDlgItem(panel_window(), identifier)
    assert control, identifier
    return control

class ListItem(C.Structure):
    _fields_ = [('mask', W.UINT), ('item', C.c_int), ('subitem', C.c_int), ('state', W.UINT),
                ('state_mask', W.UINT), ('text', C.c_void_p), ('text_capacity', C.c_int),
                ('image', C.c_int), ('parameter', W.LPARAM), ('indent', C.c_int),
                ('group_id', C.c_int), ('columns', W.UINT), ('column_array', C.c_void_p),
                ('column_formats', C.c_void_p), ('group', C.c_int)]

def select_filtered(query):
    set_text(panel_control(2006), query)
    eventually('window filter: ' + query, lambda: user.SendMessageW(panel_control(2001), 0x1004, 0, 0) == 1)
    select_row(0)

def select_row(index):
    item = ListItem()
    item.state = item.state_mask = 3  # LVIS_SELECTED | LVIS_FOCUSED
    remote = kernel.VirtualAllocEx(int(watcher._handle), None, C.sizeof(item), 0x3000, 4)
    assert remote
    try:
        written = C.c_size_t()
        assert kernel.WriteProcessMemory(int(watcher._handle), remote, C.byref(item), C.sizeof(item), C.byref(written))
        assert written.value == C.sizeof(item)
        assert user.SendMessageW(panel_control(2001), 0x102B, index, remote)
    finally:
        assert kernel.VirtualFreeEx(int(watcher._handle), remote, 0, 0x8000)

def list_cells():
    row_count = user.SendMessageW(panel_control(2001), 0x1004, 0, 0)
    buffer = C.create_unicode_buffer(2048)
    size = C.sizeof(ListItem) + C.sizeof(buffer)
    remote = kernel.VirtualAllocEx(int(watcher._handle), None, size, 0x3000, 4)
    assert remote
    rows = []
    try:
        item = ListItem()
        item.text = remote + C.sizeof(ListItem)
        item.text_capacity = len(buffer)
        for index in range(row_count):
            cells = []
            for column in range(4):
                item.subitem = column
                written = C.c_size_t()
                assert kernel.WriteProcessMemory(int(watcher._handle), remote, C.byref(item), C.sizeof(item), C.byref(written))
                user.SendMessageW(panel_control(2001), 0x1073, index, remote)
                assert kernel.ReadProcessMemory(int(watcher._handle), item.text, C.byref(buffer), C.sizeof(buffer), C.byref(written))
                cells.append(buffer.value)
            rows.append(cells)
        return rows
    finally:
        assert kernel.VirtualFreeEx(int(watcher._handle), remote, 0, 0x8000)

def click_column(column):
    window_list = panel_control(2001)
    header = user.SendMessageW(window_list, 0x101F, 0, 0)
    rectangle = W.RECT()
    assert header and user.GetClientRect(header, C.byref(rectangle))
    widths = [user.SendMessageW(window_list, 0x101D, index, 0) for index in range(4)]
    x = sum(widths[:column]) + widths[column] // 2
    y = max(1, rectangle.bottom // 2)
    point = (y << 16) | x
    user.SendMessageW(header, 0x0201, 1, point)
    user.SendMessageW(header, 0x0202, 0, point)

def ordered(column, descending=False):
    values = [row[column] for row in list_cells()]
    return len(values) == 3 and values == sorted(values, key=str.casefold, reverse=descending)

def select_mode(mode):
    combo = panel_control(2002)
    for index in range(user.SendMessageW(combo, 0x0146, 0, 0)):
        if user.SendMessageW(combo, 0x0150, index, 0) == mode:
            user.SendMessageW(combo, 0x014E, index, 0)
            user.SendMessageW(panel_window(), 0x0111, 2002 | (1 << 16), combo)
            return
    raise AssertionError('Naming mode is unavailable: ' + str(mode))

def apply_title(title=None):
    if title is not None:
        set_text(panel_control(2003), title)
    user.SendMessageW(panel_control(2004), 0x00F5, 0, 0)

def spawn_fixture(file):
    process = subprocess.Popen([str(file)], creationflags=subprocess.CREATE_NO_WINDOW)
    processes.append(process)
    eventually('fixture opens: ' + file.name, lambda: any(caption(w) == 'AWN fixture original' for w in windows(process.pid)))
    return next(w for w in windows(process.pid) if caption(w) == 'AWN fixture original'), process

screen_reader_before = W.BOOL()
user.SystemParametersInfoW(0x0046, 0, C.byref(screen_reader_before), 0)
run_key_path = r'Software\Microsoft\Windows\CurrentVersion\Run'
run_name = 'TechXplored Auto Window Naming'
try:
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, run_key_path) as key:
        startup_before = winreg.QueryValueEx(key, run_name)
except FileNotFoundError:
    startup_before = None
settings_path = r'Software\TechXplored\AutoWindowNaming'
settings_before = {}
with winreg.CreateKey(winreg.HKEY_CURRENT_USER, settings_path) as key:
    for name in ('AutomaticChatGPT', 'WindowRules'):
        try:
            settings_before[name] = winreg.QueryValueEx(key, name)
            winreg.DeleteValue(key, name)
        except FileNotFoundError:
            settings_before[name] = None
with winreg.CreateKey(winreg.HKEY_CURRENT_USER, run_key_path) as key:
    if startup_before is not None:
        winreg.DeleteValue(key, run_name)

try:
    target, first_process = spawn_fixture(fixture)
    tool = next(w for w in windows(first_process.pid) if caption(w) == 'AWN excluded tool')
    unrelated, _ = spawn_fixture(other_fixture)
    report = root / 'fixture-readonly.tsv'
    subprocess.run([str(exe), '--inspect', str(report)], check=True, timeout=20)
    assert 'AWN test — Alpha' in report.read_text('utf-8')
    assert caption(target) == 'AWN fixture original'
    checks.append({'check': 'inspection reads accessibility title without changing caption', 'passed': True})
    watcher = subprocess.Popen([str(exe), '--background'], creationflags=subprocess.CREATE_NO_WINDOW)
    eventually('automatic initial caption', lambda: caption(target) == 'AWN test — Alpha')
    user.SendMessageW(target, 0x800A, 1, 0)
    eventually('automatic chat switch', lambda: caption(target) == 'AWN test — Beta')
    second, _ = spawn_fixture(fixture)
    eventually('new window detected', lambda: caption(second) == 'AWN test — Alpha')
    assert caption(tool) == 'AWN excluded tool' and caption(unrelated) == 'AWN fixture original'
    checks.append({'check': 'tool windows and other process names excluded', 'passed': True})
    command('--pause')
    time.sleep(.9)
    user.SendMessageW(target, 0x800A, 0, 0)
    time.sleep(1.1)
    assert caption(target) == 'AWN test — Beta'
    checks.append({'check': 'pause stops automatic updates', 'passed': True})
    command('--refresh')
    eventually('manual refresh works while paused', lambda: caption(target) == 'AWN test — Alpha')
    command('--resume')
    user.SendMessageW(target, 0x800A, 2, 0)
    eventually('Unicode and line-break normalization', lambda: caption(target) == 'AWN test 猫 😀')
    user.SendMessageW(target, 0x800A, 3, 0)
    time.sleep(1.1)
    assert caption(target) == 'AWN test 猫 😀'
    checks.append({'check': 'empty titles preserve last caption', 'passed': True})
    user.SendMessageW(target, 0x800B, 1, 0)
    user.SendMessageW(target, 0x800A, 1, 0)
    time.sleep(1.1)
    assert caption(target) == 'AWN test 猫 😀'
    checks.append({'check': 'unrelated document ID rejected', 'passed': True})
    user.SendMessageW(target, 0x800B, 0, 0)
    eventually('provider recovers after title unavailable', lambda: caption(target) == 'AWN test — Beta')
    user.ShowWindow(target, 6)
    time.sleep(.3)
    user.SendMessageW(target, 0x800A, 0, 0)
    time.sleep(1.1)
    assert caption(target) == 'AWN test — Beta'
    user.ShowWindow(target, 4)
    eventually('minimized window refreshes after restore', lambda: caption(target) == 'AWN test — Alpha')
    duplicate = subprocess.run([str(exe)], timeout=5)
    assert duplicate.returncode == 0 and watcher.poll() is None
    checks.append({'check': 'duplicate launch exits and original keeps running', 'passed': True})
    tray = user.FindWindowW('TechXplored.AutoWindowNaming.1', None)
    user.SendMessageW(tray, 0x0111, 1004, 0)
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, run_key_path) as key:
        value, kind = winreg.QueryValueEx(key, run_name)
    assert value == '"' + str(exe) + '" --background' and kind == winreg.REG_SZ
    user.SendMessageW(tray, 0x0111, 1004, 0)
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, run_key_path) as key:
            winreg.QueryValueEx(key, run_name)
        raise AssertionError('Startup value was not removed')
    except FileNotFoundError:
        pass
    checks.append({'check': 'startup toggle writes quoted user-only command and removes it', 'passed': True})
    # Measure repeated UIA refreshes against one controlled provider. Other live
    # ChatGPT windows can lazily open/close RPC handles while the user works.
    command('--manage')
    user.SendMessageW(target, 0x800A, 1, 0)
    eventually('controlled provider ready for resource check', lambda: caption(target) == 'AWN test — Beta')
    select_filtered('AWN test — Beta')
    select_mode(1)
    apply_title()
    user.SendMessageW(panel_control(2005), 0x00F5, 0, 0)
    time.sleep(1.1)
    handles = W.DWORD()
    kernel.GetProcessHandleCount(int(watcher._handle), C.byref(handles))
    before = handles.value
    for index in range(12):
        user.SendMessageW(target, 0x800A, index % 2, 0)
        command('--refresh')
        time.sleep(.15)
    time.sleep(1.1)
    kernel.GetProcessHandleCount(int(watcher._handle), C.byref(handles))
    assert handles.value <= before + 8, (before, handles.value)
    checks.append({'check': 'repeated refresh handle count remains bounded', 'passed': True,
                   'before': before, 'after': handles.value, 'scope': 'One selected synthetic accessibility provider'})
    user.SendMessageW(panel_control(2005), 0x00F5, 0, 0)
    command('--manage')
    eventually('Manage windows panel opens', lambda: bool(panel_window()) and user.IsWindowVisible(panel_window()))
    set_text(panel_control(2006), 'AWN')
    eventually('all synthetic rows ready for sorting', lambda: user.SendMessageW(panel_control(2001), 0x1004, 0, 0) == 3)
    for column, label in enumerate(('title', 'application', 'naming mode', 'status')):
        click_column(column)
        eventually(label + ' header sorts ascending', lambda column=column: ordered(column))
        click_column(column)
        eventually(label + ' header toggles descending', lambda column=column: ordered(column, True))
    rows = list_cells()
    select_row(next(index for index, row in enumerate(rows) if row[1] == 'OtherApp.exe'))
    select_mode(2)
    set_text(panel_control(2003), 'AWN draft preserved while sorting')
    click_column(0)
    eventually('sorting retains the selected window and unsaved title', lambda:
        caption(panel_control(2003)) == 'AWN draft preserved while sorting' and
        list_cells()[user.SendMessageW(panel_control(2001), 0x100C, -1, 2)][1] == 'OtherApp.exe')
    set_text(unrelated, 'AWN zzz changed caption')
    command('--refresh')
    eventually('active sort survives a live caption change and refresh', lambda: ordered(0))
    assert caption(panel_control(2003)) == 'AWN draft preserved while sorting'
    checks.append({'check': 'live row reordering preserves the custom title draft', 'passed': True})
    set_text(unrelated, 'AWN fixture original')
    select_filtered('OtherApp.exe')
    assert user.SendMessageW(panel_control(2002), 0x0146, 0, 0) == 2
    checks.append({'check': 'other applications offer unchanged/custom modes only', 'passed': True})
    select_mode(2)
    apply_title('   ')
    time.sleep(.9)
    assert caption(unrelated) == 'AWN fixture original'
    checks.append({'check': 'empty custom title is rejected without changing the window', 'passed': True})
    set_text(panel_control(2003), 'AWN personal — notes 猫')
    time.sleep(1.1)
    assert caption(panel_control(2003)) == 'AWN personal — notes 猫'
    checks.append({'check': 'automatic list refresh preserves unsaved custom text', 'passed': True})
    apply_title()
    eventually('custom title applies to another application', lambda: caption(unrelated) == 'AWN personal — notes 猫')
    eventually('selected-window label tracks its updated caption', lambda: caption(panel_control(2010)) == 'Selected: AWN personal — notes 猫')
    assert user.SendMessageW(panel_control(2001), 0x1004, 0, 0) == 1
    checks.append({'check': 'selected window stays visible after its filtered caption changes', 'passed': True})
    user.SetWindowTextW(unrelated, 'Application reset its title')
    eventually('custom title is maintained after application reset', lambda: caption(unrelated) == 'AWN personal — notes 猫')
    user.ShowWindow(unrelated, 6)
    user.SetWindowTextW(unrelated, 'Application changed while minimized')
    eventually('custom titles also apply while minimized', lambda: caption(unrelated) == 'AWN personal — notes 猫')
    user.ShowWindow(unrelated, 4)
    user.SendMessageW(panel_control(2008), 0x00F5, 0, 0)
    user.SetWindowTextW(unrelated, 'AWN unmanaged natural caption')
    time.sleep(1.1)
    assert caption(unrelated) == 'AWN unmanaged natural caption'
    checks.append({'check': 'Stop renaming releases the selected application caption', 'passed': True})
    select_mode(2)
    apply_title('AWN remembered custom title')
    eventually('custom mode can be re-enabled', lambda: caption(unrelated) == 'AWN remembered custom title')

    user.SendMessageW(target, 0x800A, 1, 0)
    eventually('ChatGPT still follows chat changes independently', lambda: caption(target) == 'AWN test — Beta')
    select_filtered('AWN test — Beta')
    assert user.SendMessageW(panel_control(2002), 0x0146, 0, 0) == 3
    select_mode(0)
    apply_title()
    time.sleep(.3)
    user.SendMessageW(target, 0x800A, 0, 0)
    time.sleep(1.1)
    assert caption(target) == 'AWN test — Beta'
    checks.append({'check': 'a single ChatGPT window can be excluded', 'passed': True})
    select_mode(2)
    apply_title('AWN fixed ChatGPT title')
    eventually('ChatGPT supports a custom title', lambda: caption(target) == 'AWN fixed ChatGPT title')
    user.SendMessageW(target, 0x800A, 1, 0)
    time.sleep(1.1)
    assert caption(target) == 'AWN fixed ChatGPT title'
    checks.append({'check': 'custom ChatGPT title takes priority over automatic title', 'passed': True})
    select_mode(1)
    apply_title()
    eventually('ChatGPT switches back to automatic titles', lambda: caption(target) == 'AWN test — Beta')
    user.SendMessageW(panel_control(2005), 0x00F5, 0, 0)
    time.sleep(.3)
    user.SendMessageW(second, 0x800A, 1, 0)
    user.SendMessageW(target, 0x800A, 0, 0)
    eventually('explicit automatic choice survives disabling the default', lambda: caption(target) == 'AWN test — Alpha')
    time.sleep(1.1)
    assert caption(second) == 'AWN test — Alpha'
    checks.append({'check': 'default automatic policy can be disabled independently', 'passed': True})
    user.SendMessageW(panel_control(2005), 0x00F5, 0, 0)
    eventually('default automatic titles can be restored', lambda: caption(second) == 'AWN test — Beta')
    user.SendMessageW(panel_control(2009), 0x00F5, 0, 0)
    assert not user.IsWindowVisible(panel_window()) and watcher.poll() is None
    checks.append({'check': 'closing the panel leaves the updater running', 'passed': True})
    command('--manage')
    eventually('Manage windows can be reopened', lambda: user.IsWindowVisible(panel_window()))

    command('--quit')
    assert watcher.wait(timeout=5) == 0
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, run_key_path) as key:
        winreg.SetValueEx(key, run_name, 0, winreg.REG_SZ, '"' + str(exe.with_name('AutoWindowNaming.exe')) + '" --background')
    watcher = subprocess.Popen([str(exe), '--background'], creationflags=subprocess.CREATE_NO_WINDOW)
    user.SetWindowTextW(unrelated, 'Natural caption after updater restart')
    eventually('custom choices survive an updater restart', lambda: caption(unrelated) == 'AWN remembered custom title')
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, run_key_path) as key:
        migrated, _ = winreg.QueryValueEx(key, run_name)
    assert migrated == '"' + str(exe) + '" --background'
    checks.append({'check': 'previous executable startup registration migrates to the renamed EXE', 'passed': True})
    user.SendMessageW(target, 0x800A, 1, 0)
    eventually('automatic per-window choice survives restart', lambda: caption(target) == 'AWN test — Beta')
    assert user.RemovePropW(unrelated, 'TechXplored.AutoWindowNaming.WindowIdentity.1')
    user.SetWindowTextW(unrelated, 'AWN replacement window identity')
    time.sleep(1.6)
    assert caption(unrelated) == 'AWN replacement window identity'
    checks.append({'check': 'stale window identity cannot inherit an old custom title', 'passed': True})
    reopened, _ = spawn_fixture(other_fixture)
    time.sleep(.9)
    assert caption(reopened) == 'AWN fixture original'
    checks.append({'check': 'a reopened application starts unmanaged', 'passed': True})
    command('--quit')
    assert watcher.wait(timeout=5) == 0
    checks.append({'check': 'clean exit', 'passed': True})
    screen_reader_after = W.BOOL()
    user.SystemParametersInfoW(0x0046, 0, C.byref(screen_reader_after), 0)
    assert screen_reader_after.value == screen_reader_before.value
    checks.append({'check': 'global screen-reader setting preserved', 'passed': True})
    success = True
    print(json.dumps({'passed': True, 'checks': len(checks)}, indent=2))
finally:
    if watcher and watcher.poll() is None:
        subprocess.run([str(exe), '--quit'], timeout=5)
        try:
            watcher.wait(timeout=5)
        except subprocess.TimeoutExpired:
            watcher.terminate()
    for process in processes:
        for window in windows(process.pid):
            user.PostMessageW(window, 0x0010, 0, 0)
        try:
            process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            process.terminate()
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, settings_path) as key:
        for name, previous in settings_before.items():
            if previous is None:
                try: winreg.DeleteValue(key, name)
                except FileNotFoundError: pass
            else: winreg.SetValueEx(key, name, 0, previous[1], previous[0])
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, run_key_path) as key:
        if startup_before is None:
            try: winreg.DeleteValue(key, run_name)
            except FileNotFoundError: pass
        else: winreg.SetValueEx(key, run_name, 0, startup_before[1], startup_before[0])
    (root / 'integration-results.json').write_text(json.dumps({'checks': checks, 'passed': success}, indent=2))
