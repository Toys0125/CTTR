"""Refresh selected primary functions using the current toolkit lifter."""
import json
from pathlib import Path
import sys
from toolkit_path import TOOLKIT

PROJECT = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLKIT))
from tools.recomp import config
from tools.recomp.translator import FunctionTranslator, load_label_db


def main():
    xbe = PROJECT / "game_files/default.xbe"
    config.configure_from_xbe(str(xbe))
    config.set_game_name("Crash Tag Team Racing")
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
    traces = {int(value, 0) for value in json.loads((PROJECT / "trace-functions.json").read_text())}
    translator = FunctionTranslator(xbe.read_bytes(), functions, labels, abi_db=abi,
                                    seh_prolog=0x001F7F68, seh_epilog=0x001F7FA3,
                                    setjmp_fn=0x001F8518, longjmp_fn=0x001F849C,
                                    trace_functions=traces)
    chunks = {path: path.read_text(encoding="utf-8") for path in
              (PROJECT / "src/recomp/gen").glob("recomp_*.c")}
    changed = set()
    for value in sys.argv[1:]:
        address = int(value, 0)
        signature = f"void sub_{address:08X}(void)\n{{"
        matches = [path for path, text in chunks.items() if signature in text]
        if len(matches) != 1:
            raise ValueError(f"Expected one generated definition of {address:08X}, got {matches}")
        code = translator.translate_function(address, functions[address])
        if not code:
            raise ValueError(f"Failed to translate {address:08X}")
        path = matches[0]
        text = chunks[path]
        start = text.rfind("/**", 0, text.index(signature))
        end = text.find("/**", text.index(signature) + len(signature))
        if end < 0:
            end = len(text)
        chunks[path] = text[:start] + code.rstrip() + "\n\n" + text[end:]
        changed.add(path)
        print(f"Refreshed {address:08X} in {path.name}")
    for path in changed:
        path.write_text(chunks[path], encoding="utf-8")


if __name__ == "__main__":
    main()
