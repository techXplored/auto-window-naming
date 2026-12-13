"""Repeat the release build/launch checks. Python is a development tool only."""
import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output', type=Path)
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
executable = root / 'build/TaskbarTitleManager.exe'
assert executable.is_file(), 'Build the program first with build.cmd'
assert os.environ.get('LLVM_MINGW'), 'Set LLVM_MINGW to the build toolchain folder'
first = hashlib.sha256(executable.read_bytes()).hexdigest()
subprocess.run([os.environ['COMSPEC'], '/d', '/c', str(root / 'build.cmd')], check=True)
second = hashlib.sha256(executable.read_bytes()).hexdigest()
assert first == second, 'Rebuilding did not produce identical bytes'
audit = json.loads(subprocess.check_output([sys.executable, str(root / 'tools/verify_binary.py'),
                                           str(executable)], text=True))
portable = root / 'build/release-audit-portable-111'
results = root / 'build/test-results'
portable.mkdir(exist_ok=True)
results.mkdir(exist_ok=True)
shutil.copy2(executable, portable / executable.name)
assert {path.name for path in portable.iterdir()} == {executable.name}, 'The isolated folder must contain only the EXE'
environment = {key: os.environ[key] for key in ('SystemRoot', 'WINDIR', 'TEMP', 'TMP', 'USERPROFILE', 'APPDATA', 'LOCALAPPDATA') if key in os.environ}
environment['PATH'] = os.environ['SystemRoot'] + r'\System32'
private_report = results / 'private-inspection.tsv'
subprocess.run([str(portable / executable.name), '--inspect', str(private_report)],
               cwd=portable, env=environment, check=True, timeout=30)
user = ctypes.WinDLL('user32', use_last_error=True)
user.FindWindowW.argtypes = [ctypes.c_wchar_p, ctypes.c_wchar_p]
user.FindWindowW.restype = ctypes.c_void_p
user.GetDlgItem.argtypes = [ctypes.c_void_p, ctypes.c_int]
user.GetDlgItem.restype = ctypes.c_void_p
user.GetWindowTextW.argtypes = [ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_int]
assert not user.FindWindowW('TechXplored.AutoWindowNaming.1', None), 'Close the running updater before the isolated GUI check'
process = subprocess.Popen([str(portable / executable.name), '--background'], cwd=portable, env=environment)
try:
    deadline = time.monotonic() + 10
    while not user.FindWindowW('TechXplored.AutoWindowNaming.1', None) and time.monotonic() < deadline:
        assert process.poll() is None
        time.sleep(.1)
    assert user.FindWindowW('TechXplored.AutoWindowNaming.1', None)
    subprocess.run([str(portable / executable.name), '--manage'], env=environment, check=True, timeout=5)
    deadline = time.monotonic() + 10
    panel = None
    while time.monotonic() < deadline:
        panel = user.FindWindowW('TechXplored.AutoWindowNaming.Manager.1', None)
        if panel and all(user.GetDlgItem(panel, identifier) for identifier in range(2001, 2011)):
            break
        time.sleep(.1)
    assert panel and all(user.GetDlgItem(panel, identifier) for identifier in range(2001, 2011))
    panel_title = ctypes.create_unicode_buffer(256)
    user.GetWindowTextW(panel, panel_title, len(panel_title))
    assert panel_title.value == 'Manage windows — Taskbar Title Manager'
finally:
    subprocess.run([str(portable / executable.name), '--quit'], env=environment, timeout=5)
    try:
        assert process.wait(timeout=5) == 0
    except subprocess.TimeoutExpired:
        process.terminate()
        raise
rows = private_report.read_text('utf-8').splitlines()[1:]
report = {'passed': True, 'executable_sha256': first, 'reproducible_rebuild': True,
          'isolated_folder_with_system_path_only': True, 'binary_audit': audit,
          'isolated_native_manager_opened': True,
          'native_manager_title': panel_title.value,
          'live_window_count': len(rows), 'available_document_title_count': sum(row.endswith('\tOK') for row in rows),
          'private_report_published': False,
          'scope': 'Current Windows machine; this is not a separate clean-VM test.'}
target = args.output or results / 'release-audit.json'
target.parent.mkdir(parents=True, exist_ok=True)
target.write_text(json.dumps(report, indent=2) + '\n', 'utf-8')
print(json.dumps(report, indent=2))
