"""Lift measured missing entries without regenerating every primary C chunk."""
import json
from pathlib import Path
import sys
from toolkit_path import TOOLKIT

PROJECT = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLKIT))
from tools.disasm.loader import load_image
from tools.recomp import config
from tools.recomp.disasm import Disassembler
from tools.recomp.translator import FunctionTranslator, load_label_db


def main():
    xbe = PROJECT / "game_files/default.xbe"
    config.configure_from_xbe(str(xbe))
    config.set_game_name("Crash Tag Team Racing")
    image = load_image(str(xbe), str(xbe.with_name("default_analysis.json")))
    analysis = PROJECT / "analysis"
    entries = json.loads((analysis / "disasm/functions.json").read_text())
    functions = {}
    for entry in entries:
        address = int(entry["start"], 16)
        entry["end"] = int(entry["end"], 16)
        functions[address] = entry
    labels = load_label_db(str(analysis / "disasm/labels.json"))
    abi = {int(entry["address"], 16): entry for entry in
           json.loads((analysis / "abi/abi_functions.json").read_text())}
    measured = json.loads((PROJECT / "runtime-seeds.json").read_text())
    wanted = sorted({int(entry["start"], 16) for entry in measured} - functions.keys())
    decoder = Disassembler()
    spans = []
    for address in wanted:
        section = image.get_section_at_va(address)
        if section is None or not section.executable:
            raise ValueError(f"Measured address {address:08X} is not executable")
        raw = image.get_section_data(section)
        instructions = decoder.disassemble_cfg(
            raw, section.virtual_addr, section.virtual_addr + len(raw),
            {address}, stop_addresses=set(functions))
        if not instructions:
            raise ValueError(f"No instructions at {address:08X}")
        end = max(insn.end_address for insn in instructions)
        functions[address] = {"start": f"0x{address:08X}", "end": end,
                              "size": end - address, "name": f"sub_{address:08X}",
                              "detection_method": "seed_vtable_thunk"}
        labels[address] = f"sub_{address:08X}"
        spans.append({"start": f"0x{address:08X}", "end": f"0x{end:08X}",
                      "source": "runtime target, bounded reachable CFG"})
    translator = FunctionTranslator(image.raw_data, functions, labels, abi_db=abi,
                                    seh_prolog=0x001F7F68,
                                    seh_epilog=0x001F7FA3,
                                    setjmp_fn=0x001F8518, longjmp_fn=0x001F849C)
    output = ['/* Measured missing entries; regenerate with supplement.py. */',
              '#define RECOMP_GENERATED_CODE', '#include "gen/recomp_funcs.h"']
    for address in wanted:
        output.append(f"void sub_{address:08X}(void);")
    for address in wanted:
        code = translator.translate_function(address, functions[address])
        if not code:
            raise ValueError(f"Translation failed for {address:08X}")
        if address == 0x002B36C0:
            code = code.replace("void sub_002B36C0(void)", "void sub_002B36C0_gen(void)")
        output.append(code)
    output += ["recomp_func_t recomp_lookup_observed(uint32_t address)", "{", "    switch (address) {"]
    output += [f"    case 0x{address:08X}: return sub_{address:08X};" for address in wanted]
    output += ["    default: return NULL;", "    }", "}", ""]
    path = PROJECT / "src/recomp/observed.c"
    path.write_text("\n".join(output), encoding="utf-8")
    (analysis / "observed-spans.json").write_text(json.dumps(spans, indent=2))
    print("Supplemental entries:", spans)


if __name__ == "__main__":
    main()
