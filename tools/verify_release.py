"""Repeat the release build/launch checks. Python is a development tool only."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output', type=Path)
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
executable = root / 'build/AutoWindowNaming.exe'
assert executable.is_file(), 'Build the program first with build.cmd'
assert os.environ.get('LLVM_MINGW'), 'Set LLVM_MINGW to the build toolchain folder'
first = hashlib.sha256(executable.read_bytes()).hexdigest()
subprocess.run([os.environ['COMSPEC'], '/d', '/c', str(root / 'build.cmd')], check=True)
second = hashlib.sha256(executable.read_bytes()).hexdigest()
assert first == second, 'Rebuilding did not produce identical bytes'
audit = json.loads(subprocess.check_output([sys.executable, str(root / 'tools/verify_binary.py'),
                                           str(executable)], text=True))
portable = root / 'build/release-audit-portable'
results = root / 'build/test-results'
portable.mkdir(exist_ok=True)
results.mkdir(exist_ok=True)
shutil.copy2(executable, portable / executable.name)
environment = {key: os.environ[key] for key in ('SystemRoot', 'WINDIR', 'TEMP', 'TMP', 'USERPROFILE', 'APPDATA', 'LOCALAPPDATA') if key in os.environ}
environment['PATH'] = os.environ['SystemRoot'] + r'\System32'
private_report = results / 'private-inspection.tsv'
subprocess.run([str(portable / executable.name), '--inspect', str(private_report)],
               cwd=portable, env=environment, check=True, timeout=30)
rows = private_report.read_text('utf-8').splitlines()[1:]
report = {'passed': True, 'executable_sha256': first, 'reproducible_rebuild': True,
          'isolated_folder_with_system_path_only': True, 'binary_audit': audit,
          'live_window_count': len(rows), 'available_document_title_count': sum(row.endswith('\tOK') for row in rows),
          'private_report_published': False,
          'scope': 'Current Windows machine; this is not a separate clean-VM test.'}
target = args.output or results / 'release-audit.json'
target.parent.mkdir(parents=True, exist_ok=True)
target.write_text(json.dumps(report, indent=2) + '\n', 'utf-8')
print(json.dumps(report, indent=2))
