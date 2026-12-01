# Temporary xboxrecomp integration patches

These patches retain the CTTR runtime changes while they await upstream
integration. The submodule still pins the exact validated commit
`c1033d458cda08749b3c96d5965e150c5da9ea0f`, based on upstream v0.18.0
`37b61d589168adee3680fabd51805ee81427bf07`.

From the project root, before updating submodules:

```powershell
python tools/setup_toolkit.py
git submodule update --init --recursive
```

The helper clones upstream when necessary, imports the four local commits, and
checks out the pinned revision. Repeating the command verifies the patches
again without changing an existing checkout at that revision. It refuses to
switch away from a checkout with tracked edits, and Git protects untracked
files from being overwritten. No Git author configuration, Python packages,
private remote, or external Git bundle is required.

`series.json` records the public upstream baseline, target commit and patch
order. Each `.patch` is a binary-capable, full-index Git diff against the
commit's first parent. Each `.commit` contains the original raw Git commit
metadata, preserving author, committer, timestamps, message and merge parents.
These are not a `git am` series: the integration commit has two parents.
Recovery uses a temporary index and checks the resulting tree SHA before
writing the original commit object and verifying its SHA. The root
`.gitattributes` preserves exact patch and metadata bytes across platforms.

| Order | Change | Original commit |
| --- | --- | --- |
| 1 | Saved CTTR runtime and recompiler work | `c7b39a8` |
| 2 | Merge that runtime onto upstream v0.18.0 | `fad3e04` |
| 3 | Bounded CFG probes alongside decode caching | `dcf376c` |
| 4 | Preserve host PCM periods across EP control writes | `c1033d4` |

The first commit's parent, `eb0aa1d5fcb1ca34cdb6470fcfa471d87f431d73`,
is already in the public baseline's history. All remaining objects come from
these patches. To verify recovery separately from the working submodule:

```powershell
python tools/setup_toolkit.py --toolkit-dir build/toolkit-recovery-check
git -C build/toolkit-recovery-check rev-parse HEAD
git -C build/toolkit-recovery-check fsck --strict
```

After upstream accepts the changes, update the submodule to the chosen public
commit and remove this temporary series and its recovery helper together.
