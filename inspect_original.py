"""Inspect a bounded original-XBE function with local Ghidra through REA CLI."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

PROJECT = Path(__file__).resolve().parent
TOOLKIT = PROJECT.parent / "xboxrecomp"
sys.path.insert(0, str(TOOLKIT))
from tools.disasm.loader import load_image


def main():
    address, size = (int(v, 0) for v in sys.argv[1:3])
    xbe = PROJECT / "game_files/default.xbe"
    image = load_image(str(xbe), str(xbe.with_name("default_analysis.json")))
    data = image.read_bytes_at_va(address, size)
    if data is None or len(data) != size:
        raise ValueError("Requested span is not file-backed")
    out = PROJECT / "analysis/rea"
    out.mkdir(parents=True, exist_ok=True)
    stem = f"function_{address:08X}"
    binary = out / f"{stem}.bin"
    binary.write_bytes(data)
    manifest = {
        "original_xbe": str(xbe),
        "original_sha256": hashlib.sha256(xbe.read_bytes()).hexdigest(),
        "original_file_offset": image.va_to_file_offset(address),
        "virtual_address": f"0x{address:08X}", "length": size,
        "derived_sha256": hashlib.sha256(data).hexdigest(),
        "limitation": "Isolated function bytes omit external code/data and loader state.",
    }
    (out / f"{stem}.manifest.json").write_text(json.dumps(manifest, indent=2))
    # Reuse the reference project's verified address-preserving PE exporter.
    # Windows REA/Ghidra accepts PE, but not raw x86 input. Never execute it.
    sys.path.insert(0, "C:/Users/mgsta/cttr/tools")
    from xbe import Xbe
    carrier = out / "default.analysis.exe"
    pe = Xbe(xbe.read_bytes()).analysis_pe()
    if not carrier.exists() or carrier.read_bytes() != pe:
        carrier.write_bytes(pe)
    manifest["analysis_carrier"] = str(carrier)
    manifest["analysis_carrier_sha256"] = hashlib.sha256(pe).hexdigest()
    manifest["carrier_limitation"] = "Synthetic PE headers, merged RWX section, no Xbox loader semantics; static analysis only."
    (out / f"{stem}.manifest.json").write_text(json.dumps(manifest, indent=2))
    env = dict(os.environ, GHIDRA_INSTALL_DIR=str(PROJECT.parent / "ghidra_12.1.2_PUBLIC"))
    command = ["npx.cmd", "-y", "rea-agents@6.5.0", "function", str(carrier),
               f"0x{address:08X}",
               "--provider", "ghidra", "--snapshot", str(out / f"{stem}.snapshot.json"),
               "--format", "json", "--full-output"]
    with (out / f"{stem}.evidence.json").open("w", encoding="utf-8") as stream, \
         (out / f"{stem}.stderr.log").open("w", encoding="utf-8") as errors:
        result = subprocess.run(command, env=env, cwd=TOOLKIT, stdout=stream,
                                stderr=errors, timeout=180)
    print(f"REA exit {result.returncode}; evidence: {out / (stem + '.evidence.json')}")
    return result.returncode


if __name__ == "__main__":
    raise SystemExit(main())
