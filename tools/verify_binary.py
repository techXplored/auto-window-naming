"""Audit a release PE using only Python's standard library (development only)."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('executable', type=Path)
args = parser.parse_args()
data = args.executable.read_bytes()
assert data[:2] == b'MZ'
pe = struct.unpack_from('<I', data, 0x3c)[0]
assert data[pe:pe + 4] == b'PE\0\0'
machine, sections = struct.unpack_from('<HH', data, pe + 4)
optional_size = struct.unpack_from('<H', data, pe + 20)[0]
optional = pe + 24
assert machine == 0x8664 and struct.unpack_from('<H', data, optional)[0] == 0x20b
section_table = optional + optional_size

def offset(rva):
    for index in range(sections):
        section = section_table + index * 40
        virtual_size, virtual_address, raw_size, raw_address = struct.unpack_from('<IIII', data, section + 8)
        if virtual_address <= rva < virtual_address + max(virtual_size, raw_size):
            return raw_address + rva - virtual_address
    raise AssertionError('RVA outside sections')

def cstring(position):
    end = data.index(0, position)
    return data[position:end].decode('ascii')

imports_rva = struct.unpack_from('<I', data, optional + 112 + 8)[0]
position = offset(imports_rva)
imports = []
while any(data[position:position + 20]):
    name_rva = struct.unpack_from('<I', data, position + 12)[0]
    imports.append(cstring(offset(name_rva)))
    position += 20
expected = {'kernel32.dll', 'user32.dll', 'shell32.dll', 'ole32.dll', 'oleaut32.dll', 'oleacc.dll', 'advapi32.dll', 'gdi32.dll', 'comctl32.dll'}
assert {name.lower() for name in imports} == expected, imports
assert struct.unpack_from('<II', data, optional + 112 + 13 * 8) == (0, 0), 'Unexpected delay imports'
assert struct.unpack_from('<II', data, optional + 112 + 14 * 8) == (0, 0), 'Unexpected CLR runtime header'
flags = struct.unpack_from('<H', data, optional + 70)[0]
assert flags & 0x20 and flags & 0x40 and flags & 0x100, 'Missing ASLR/NX flags'
assert struct.unpack_from('<H', data, optional + 68)[0] == 2, 'Expected Windows GUI subsystem'
print(json.dumps({'passed': True, 'architecture': 'x64', 'bytes': len(data),
    'sha256': hashlib.sha256(data).hexdigest(), 'imports': imports,
    'clr_header': False, 'delay_imports': False, 'aslr': True, 'nx': True,
    'high_entropy_va': True}, indent=2))
