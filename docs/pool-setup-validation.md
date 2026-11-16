# Pool Day setup validation

The missing-map failure was a delivery problem: converted Pool assets were
intentionally excluded from Git, but builds never ran the importer. Compiling
the latest source therefore did not install the map on another PC.

## Setup and build checks

- A real first install began with an empty destination and no private tool
  runtime. Windows PowerShell 5.1 downloaded and verified Python, installed the
  converter dependencies privately, downloaded the pinned original Pool archive,
  extracted it with Windows tar, converted it without a Counter-Strike path,
  validated the runtime hashes, and copied the result into an empty build folder.
- A second install used the cached source archive and retained concise output.
  Existing complete maps skip downloading and do not require Python to be found.
- **7 PowerShell setup checks passed:** installed-file validation, copying into
  paths containing spaces, matching copied files, missing-file failure,
  corrupt-file failure, restoration, and preservation after a failed reinstall.
- **16 Python importer checks passed:** actual archive conversion and independent
  geometry verification, original-sky compatibility, corrupt input, interrupted
  conversion, publication/rollback failures, unrelated-directory preservation,
  junction rejection, and quiet output.
- Independent geometry verification checked 9,103 exact vertices, 1,958 faces
  and UV sets, 5,187 triangles, and 87,204 palette/lightmap samples with no pixel
  differences. The automatic sky is explicitly recorded as the compatible
  bundled Dust II background; it is not claimed to be Pool's original sky.
- The native game rebuilt successfully and copied its runtime assets. Batch
  fixtures verified success, argument forwarding, toolchain/compiler failure,
  unknown-option rejection, and correct nonzero exit codes.
- A packaging fixture used a stub compiler to test assembly and the actual ZIP
  operation. Dust II and all repair files were present; local Pool data was
  excluded. Invalid cleanup paths and junctions were rejected. That fixture is
  deliberately not a playable game or a release build.

## Native game checks

The rebuilt executable passed the Pool geometry/gameplay suite (37 checks),
general UDP networking (79), and menus (47). The Pool suite was then repeated
using files produced by the fresh automatic installation and passed all 37.
The same fresh map also passed **76 PvP UDP checks** and **139 Evolution UDP
checks**, including a complete twenty-stage match through the winning Katana
kill.
An asset-free installation also passed all 79 networking checks, exercising
the actual missing-Pool rejection and the new repair instruction. The tested
engine SHA-256 was `B2BD028A609AE31AEBDDDCAB3483D3CB50D8804F6AC6A4049004EB774C419247`.

Tests run on private inactive Windows desktops. UDP tests use real localhost
sockets; no claim is made about testing on the friends' physical PCs.

## Reproduction

```powershell
build.bat --no-pause
install-pool-map.bat
powershell -File tools/test-pool-setup.ps1 -MapPath assets/maps/pool_day
python tools/test_pool_install.py --archive path/to/fy_pool_day_60bca.rar
.\tools\run-headless-tests.ps1 -Build build_pool_setup_review -Label pool-fresh -Environment @{MW4_PVP_TEST_MAP='pool_day'} -Suites @('pool-test','pvp-nettest','evolution-nettest')
```

The ignored `build_pool_setup_validation` folder retains install logs, importer
and PowerShell regression logs, the geometry report, and packaging fixtures.
`build_pool_setup_review` retains the playable build and native test manifests.
No downloaded original map assets or private Python binaries are committed.

## Direct batch launcher follow-up — 16 November 2026

`build.bat` now explicitly calls `install-pool-map.bat -NoSync` after toolchain
setup and before compilation. The child installer suppresses its pause while
the outer build retains the final pause. The PowerShell build continues to
validate and copy the installed map into the output folder.

Ten batch control-flow checks passed in a temporary checkout path containing
spaces, using stub PowerShell stages: normal and double-click execution,
optional-map skipping, installer/toolchain/compiler failures, unknown options,
quoted argument forwarding, and standalone installer exit/pause behavior.
The real installer batch also completed successfully against the installed map
without an intermediate keypress. All six existing Windows installer checks
passed, including runtime copying and rejection of missing or corrupt data.

This follow-up tested launcher orchestration and installation. The game
compilation and gameplay results earlier in this document belong to the
original Pool setup update.
