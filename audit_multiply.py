"""Find primary functions requiring the fixed narrow MUL/IMUL translation."""
import json
from pathlib import Path
import sys
import capstone
from toolkit_path import TOOLKIT

PROJECT = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLKIT))
from tools.disasm.loader import load_image

image = load_image(str(PROJECT / "game_files/default.xbe"),
                   str(PROJECT / "game_files/default_analysis.json"))
decoder = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
decoder.detail = True
affected = []
for entry in json.loads((PROJECT / "analysis/disasm/functions.json").read_text()):
    start, end = int(entry["start"], 16), int(entry["end"], 16)
    section = image.get_section_at_va(start)
    if section is None:
        continue
    raw = image.get_section_data(section)
    offset = start - section.virtual_addr
    hits = []
    for insn in decoder.disasm(raw[offset:offset + end - start], start):
        if insn.mnemonic in ("mul", "imul") and len(insn.operands) == 1 and insn.operands[0].size < 4:
            hits.append(f"{insn.address:08X}: {insn.mnemonic} {insn.op_str}")
    if hits:
        affected.append({"start": f"0x{start:08X}", "instructions": hits})
(PROJECT / "analysis/narrow-multiply.json").write_text(json.dumps(affected, indent=2))
for item in affected:
    print(item["start"], "; ".join(item["instructions"]))
