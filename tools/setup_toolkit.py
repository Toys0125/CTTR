"""Recover the pinned xboxrecomp commit from upstream history and local patches.

Uses only Python's standard library and Git. Existing tracked edits are never
overwritten. A temporary Git index keeps patch recovery out of the working tree.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PATCHES = ROOT / "patches" / "xboxrecomp"


def git(toolkit, *args, data=None, env=None):
    return subprocess.run(
        ["git", "-C", str(toolkit), *args], input=data, env=env,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True,
    ).stdout


def recover(toolkit):
    manifest = json.loads((PATCHES / "series.json").read_text(encoding="utf-8"))
    target = manifest["target"]
    fresh = not toolkit.exists() or not any(toolkit.iterdir())
    if fresh:
        subprocess.run(
            ["git", "clone", "--no-checkout", manifest["upstream"], str(toolkit)],
            check=True,
        )
    else:
        top = Path(os.fsdecode(git(toolkit, "rev-parse", "--show-toplevel")).strip())
        if top.resolve() != toolkit.resolve():
            raise ValueError(f"Not a toolkit Git checkout: {toolkit}")

    # Reject a mismatched series before changing the checked-out revision.
    pin = git(ROOT, "ls-tree", "HEAD", "xboxrecomp").decode().split()
    if pin[:2] != ["160000", "commit"] or pin[2] != target:
        raise ValueError("Patch series target does not match the committed submodule pin")
    if not fresh:
        head = git(toolkit, "rev-parse", "HEAD").decode().strip()
        if head != target and git(toolkit, "status", "--porcelain", "--untracked-files=no"):
            raise ValueError("Toolkit has tracked edits; preserve them before switching revisions")

    try:
        git(toolkit, "cat-file", "-e", manifest["base"] + "^{commit}")
    except subprocess.CalledProcessError:
        git(toolkit, "fetch", "origin", manifest["base"])

    with tempfile.TemporaryDirectory(prefix="cttr-toolkit-") as temp:
        env = dict(os.environ, GIT_INDEX_FILE=str(Path(temp) / "index"))
        for entry in manifest["commits"]:
            raw = (PATCHES / entry["metadata"]).read_bytes()
            headers = raw.split(b"\n\n", 1)[0].splitlines()
            tree = next(line[5:].decode() for line in headers if line.startswith(b"tree "))
            parents = [line[7:].decode() for line in headers if line.startswith(b"parent ")]
            for parent in parents:
                git(toolkit, "cat-file", "-e", parent + "^{commit}")
            git(toolkit, "read-tree", parents[0], env=env)
            git(toolkit, "apply", "--cached", "--whitespace=nowarn",
                str(PATCHES / entry["patch"]), env=env)
            actual_tree = git(toolkit, "write-tree", env=env).decode().strip()
            if actual_tree != tree:
                raise ValueError(f"Tree mismatch recovering {entry['commit']}: {actual_tree}")
            actual_commit = git(toolkit, "hash-object", "-t", "commit", "-w", "--stdin",
                                data=raw).decode().strip()
            if actual_commit != entry["commit"]:
                raise ValueError(f"Commit metadata mismatch: {actual_commit}")
            print(f"Verified {actual_commit}", flush=True)

    # Git refuses checkout if an untracked file would be overwritten.
    head = git(toolkit, "rev-parse", "HEAD").decode().strip()
    if fresh or head != target:
        git(toolkit, "checkout", "--detach", target)
    if toolkit.resolve() == (ROOT / "xboxrecomp").resolve():
        git(ROOT, "submodule", "init", "--", "xboxrecomp")
        git(ROOT, "submodule", "absorbgitdirs", "--", "xboxrecomp")
    print(f"Toolkit ready at {target}: {toolkit}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--toolkit-dir", type=Path, default=ROOT / "xboxrecomp",
                        help="alternate checkout for recovery verification")
    args = parser.parse_args()
    try:
        recover(args.toolkit_dir.resolve())
    except subprocess.CalledProcessError as error:
        if error.stderr:
            print(os.fsdecode(error.stderr).strip())
        raise SystemExit(f"Git failed during toolkit setup (exit {error.returncode})")
    except (ValueError, OSError) as error:
        raise SystemExit(str(error))


if __name__ == "__main__":
    main()
