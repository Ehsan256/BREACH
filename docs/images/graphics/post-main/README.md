# Updated main reference

Collected from `765c302`, which merges `origin/main` at `3432ac4` into the isolated
graphics worktree. This is the pre-PBR comparison for subsequent work. The main
worktree was not modified.

- Clean build; all 46 headless suites pass. See [validation.txt](validation.txt).
- Twenty 1920x1080 benchmark rows, all four tiers: [report](report.md),
  [CSV](benchmarks.csv). Raw logs and JSON include commands and engine/config hashes.
- Eighteen fixed-pose Desert Outpost PNGs: nine subjects at MEDIUM and ULTRA.
  [captures.json](captures.json) records every command and binary hash.
- [Visual review](review.md) records remaining weaknesses in the reference.

Reproduce from the repository root:

```powershell
./tools/bench-graphics.ps1 -Build build_main_verified -OutDir docs/images/graphics/post-main
./tools/capture-graphics.ps1 -Build build_main_verified -OutDir docs/images/graphics/post-main -Tiers Medium,Ultra -Resolution 1920x1080 -Only d2-spawnview,d2-oasis,d2-rocks,d2-market,d2-tents,d2-fort,d2-overview,d2-enemy,d2-explosion
python tools/report-graphics.py docs/images/graphics/post-main --label "Merged-main reference"
```
