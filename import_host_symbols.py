"""Validate a local Cxbx symbol cache against the original XBE for host bridging.

This imports evidence only; it never replaces functions or modifies the game.
"""
import argparse
import configparser
import hashlib
import json
import struct
from pathlib import Path
from capstone import Cs, CS_ARCH_X86, CS_MODE_32

parser = argparse.ArgumentParser()
parser.add_argument('--cache', type=Path, required=True)
parser.add_argument('--xbe', type=Path, required=True)
parser.add_argument('--output', type=Path, default=Path('native-api-map.json'))
args = parser.parse_args()
cache = configparser.ConfigParser()
cache.optionxform = str
cache.read(args.cache)
assert cache['Certificate']['TitleIDHex'].lower() == '0x56550041'
assert cache['Libs']['BuildVersion'] == '5849'
raw = args.xbe.read_bytes()
assert raw[:4] == b'XBEH'
image_base = struct.unpack_from('<I', raw, 0x104)[0]
count, table = struct.unpack_from('<II', raw, 0x11C)
sections = []
for index in range(count):
    header = table-image_base+index*56
    va, size, file_offset, file_size, name_va = struct.unpack_from('<IIIII', raw, header+4)
    name_offset = name_va-image_base
    name = raw[name_offset:raw.index(0, name_offset)].decode('ascii', 'replace')
    sections.append((va, size, file_offset, file_size, name))
decoder = Cs(CS_ARCH_X86, CS_MODE_32)
functions = {int(item['start'], 16) for item in json.loads(Path('analysis/disasm/functions.json').read_text())}
records = []
for name, value in cache['Symbols'].items():
    va = int(value, 0)
    section = next((s for s in sections if s[0] <= va < s[0]+s[3]), None)
    if section is None:
        continue
    base, _, file_offset, file_size, section_name = section
    code = raw[file_offset+va-base:file_offset+min(file_size, va-base+128)]
    prefix = []
    cleanup = None
    for instruction in decoder.disasm(code, va):
        prefix.append(f'{instruction.address:08X}: {instruction.mnemonic} {instruction.op_str}'.strip())
        if instruction.mnemonic == 'ret':
            cleanup = int(instruction.op_str, 0) if instruction.op_str else 0
            break
        if len(prefix) >= 32:
            break
    records.append({'name': name, 'va': f'0x{va:08X}', 'section': section_name,
                    'detected_function_start': va in functions,
                    'entry_sha256_32': hashlib.sha256(code[:32]).hexdigest(),
                    'observed_ret_cleanup_bytes': cleanup, 'entry_disassembly': prefix})
assert next(r for r in records if r['name'] == 'CDevice_KickOff')['va'] == '0x00254F90'
document = {'title_id': '56550041', 'xdk': 5849, 'symbol_cache': args.cache.name,
            'xbe_sha256': hashlib.sha256(raw).hexdigest(),
            'note': 'Cache names are candidates; bytes and live ABI must be verified before replacement.',
            'functions': records}
args.output.write_text(json.dumps(document, indent=2)+'\n')
print(f'Imported {len(records)} mapped API candidates; {sum(r["detected_function_start"] for r in records)} detected function starts')
print(f'Audio candidates: {sum("Sound" in r["name"] or "Mcpx" in r["name"] for r in records)}')
print(f'XBE SHA256: {document["xbe_sha256"]}')
