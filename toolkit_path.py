"""Resolve the patched toolkit, or an explicitly selected development checkout."""
import os
from pathlib import Path

TOOLKIT = Path(os.environ.get("XBOXRECOMP_DIR") or
               Path(__file__).resolve().parent / ".toolkit" / "xboxrecomp").resolve()
