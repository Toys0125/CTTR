"""Read-only xrefs in the preserved running image; no process mutation."""
import re
import struct
from pathlib import Path
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

p = Path('build/RelWithDebInfo/crash_tag_team_racing.verified-native-30fps.exe')
b = p.read_bytes()
pe = struct.unpack_from('<I', b, 60)[0]
base = struct.unpack_from('<Q', b, pe+24+24)[0]
section = pe+24+struct.unpack_from('<H', b, pe+20)[0]
sections = [struct.unpack_from('<8sIIII', b, section+i*40) for i in range(struct.unpack_from('<H', b, pe+6)[0])]
def rva(offset):
    for name, size, va, raw_size, raw in sections:
        if raw <= offset < raw+raw_size:
            return va+offset-raw
    raise ValueError(offset)

marker = b.index(b'[APU] MCPX APU initialized (standalone)')
target = rva(marker)
text = next(s for s in sections if s[0].startswith(b'.text'))
_, _, text_va, text_size, text_raw = text
cs = Cs(CS_ARCH_X86, CS_MODE_64)
for match in re.finditer(rb'[\x48\x4c]\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]', b[text_raw:text_raw+text_size]):
    at = text_raw+match.start()
    if rva(at)+7+struct.unpack_from('<i',b,at+3)[0] != target:
        continue
    print('APU init diagnostic xref',hex(rva(at)))
    # Start at each instruction rather than guessing the function boundary.
    for m in re.finditer(rb'\x48\x89[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]',b[max(text_raw,at-1400):at]):
        pos=max(text_raw,at-1400)+m.start()
        dest=rva(pos)+7+struct.unpack_from('<i',b,pos+3)[0]
        print('global pointer store',hex(rva(pos)),'-> RVA',hex(dest),'live',hex(0x7ff709b30000+dest))
    for ins in cs.disasm(b[at-96:at+64],base+rva(at)-96):
        print(hex(ins.address-base),ins.mnemonic,ins.op_str)
