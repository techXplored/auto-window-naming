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
exe = source / 'build/AutoWindowNaming.exe'
subprocess.run([str(compiler), '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror', '-municode', '-mwindows',
                str(source / 'tests/window_fixture.c'), '-o', str(fixture),
                '-luiautomationcore', '-lole32', '-loleaut32', '-luuid'], check=True)
shutil.copy2(fixture, other_fixture)

user = C.WinDLL('user32', use_last_error=True)
kernel = C.WinDLL('kernel32', use_last_error=True)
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
kernel.GetProcessHandleCount.argtypes = [W.HANDLE, C.POINTER(W.DWORD)]

checks = []
processes = []
watcher = None
success = False
running_window = user.FindWindowW('TechXplored.AutoWindowNaming.1', None)
assert not running_window, 'An existing C watcher must be stopped before integration tests'

def caption(window):
    text = C.create_unicode_buffer(2048)
    user.GetWindowTextW(window, text, len(text))
    return text.value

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
assert startup_before is None, 'Preserve an existing native startup entry before this test'

try:
    target, first_process = spawn_fixture(fixture)
    tool = next(w for w in windows(first_process.pid) if caption(w) == 'AWN excluded tool')
    unrelated, _ = spawn_fixture(other_fixture)
    report = root / 'fixture-readonly.tsv'
    subprocess.run([str(exe), '--inspect', str(report)], check=True, timeout=20)
    assert 'AWN test — Alpha' in report.read_text('utf-8')
    assert caption(target) == 'AWN fixture original'
    checks.append({'check': 'inspection reads accessibility title without changing caption', 'passed': True})
    watcher = subprocess.Popen([str(exe)], creationflags=subprocess.CREATE_NO_WINDOW)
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
    assert value == '"' + str(exe) + '"' and kind == winreg.REG_SZ
    user.SendMessageW(tray, 0x0111, 1004, 0)
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, run_key_path) as key:
            winreg.QueryValueEx(key, run_name)
        raise AssertionError('Startup value was not removed')
    except FileNotFoundError:
        pass
    checks.append({'check': 'startup toggle writes quoted user-only command and removes it', 'passed': True})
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
                   'before': before, 'after': handles.value})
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
    (root / 'integration-results.json').write_text(json.dumps({'checks': checks, 'passed': success}, indent=2))
