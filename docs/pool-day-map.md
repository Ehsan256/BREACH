# Pool Day — original GoldSource map import

**POOL DAY - CLASSIC** is map 27 (`pool_day`, with `pool` and `fy_pool_day`
aliases). It loads the actual original `fy_pool_day.bsp` by **Squall**, using
the same GoldSource geometry and collision pipeline as Dust II. It is not a
hand-built reconstruction.

The local import contains 9,103 vertices, 5,187 triangles, two texture/lightmap
atlas pages, 3,049 collision nodes and 202 transparent surface groups. Original
coordinates, texture mapping, lighting, lockers, tiled rooms, diving board,
signs, pools and initial stall-door positions are retained. Both sets of
sixteen original team starts are grounded on their original floors. Map bounds,
bot routes and the minimap use Pool Day's dimensions rather than Dust II's.

Play it in practice, Team Deathmatch, Free For All, Kill Confirmed, Hardpoint,
Evolution or Knives. Modes that require incompatible objectives are not offered.
The existing BREACH weapons and rules apply. Source Counter-Strike weapon
pickups, economy, entity scripts, rotating-door interactions and the sound-button
easter egg are not executed; doors retain their original closed poses. This is
an import of the map's geometry and presentation, not the Counter-Strike engine.

The main pool supports swimming, diving and climbing out with forward + jump.
The smaller pool is shallow water. The original water and translucent shower
surfaces render in a separate sorted transparency pass. Water does not become
bulletproof; solid translucent surfaces keep their source collision. Surface
swimmers can use the existing collision-checked mantle without measuring reach
from the bottom of the pool. Ordinary dry-ground mantle limits stay unchanged.

## Local installation and asset rights

### Install or repair on each player's PC

Run **`build.bat`** after pulling the latest source. It automatically calls
`install-pool-map.bat` before compiling, with no separate installer keypress.
Friends do not need to run both batch files. Both `build.bat` and
`build.ps1` install Pool Day when needed and copy the runtime assets beside the
executable. An existing valid installation is reused. Building code alone with
the older script did not install this map: its converted files are local and
excluded from Git, so a fresh checkout could compile but fail to join Pool Day.

If the game is already built, double-click **`install-pool-map.bat`** instead.
It repairs the local map and copies it into `build/assets/maps/pool_day` without
recompiling. Restart the game afterwards. For another build folder:

```powershell
.\install-pool-map.ps1 -BuildDir build_evolution_arcade_review
```

The same repair scripts and importer are included beside the executable in
builds and release ZIPs. From an extracted release, run `install-pool-map.bat`
in the game's folder. Release ZIPs include the tracked Dust II assets needed
for setup, while each player downloads and converts Pool Day locally.

The installer downloads the verified original archive and prepares its Python
tools locally when needed. No Counter-Strike installation is required. Windows
`tar.exe` can extract the archive; UnRAR is supported as a fallback. Internet
access is needed for a first install; download or conversion failure stops a
normal build with an error instead of reporting the map ready.

Automatic setup uses the already bundled Dust II sky atlas as an explicitly
recorded **background fallback**. Pool Day's geometry, embedded textures,
lightmaps, collision and water remain the original map data. The fallback is
not the original Pool Day `desert` sky. To import that original sky, use the
manual command below with a local Counter-Strike/Half-Life installation.

For an intentional offline build without optional-map installation, use
`build.bat --skip-optional-maps` or `build.ps1 -SkipOptionalMaps`. That build can
only join Pool Day if its map files are already installed. `build.bat --no-pause`
disables its final keypress for automated runs.

### Source and manual import

The source is [Squall's original Pool Day listing](https://gamebanana.com/mods/86562),
archive `fy_pool_day_60bca.rar`. The original BSP SHA256 is
`fb22ba78a20d762a7114bdd56d62ec01794695ac48c6777f1bbd676ab769d208`.
The importer verifies that hash and, when downloading, the published archive
checksum. It never executes downloaded code. All 29 supplied map textures are
embedded in the BSP. Manual import with `--game-dir` reads the original `desert`
sky from the user's local Counter-Strike/Half-Life installation; automatic setup
records the bundled sky fallback in provenance instead.

The listing displays **CC BY-NC-ND 4.0**, while its permission checklist also
requires asking before redistribution, modification/distribution or reuse in
another mod. The included readme supplies credits but no further permission.
The [CC license](https://creativecommons.org/licenses/by-nc-nd/4.0/legalcode.en)
permits necessary technical format changes; the conflicting redistribution
terms have not been resolved. Accordingly, **the third-party map and converted
assets remain local and are excluded from Git**. This PR supplies the importer,
runtime support and tests. It does not grant permission to sell or republish
the assets. Original map, texture and sky ownership remains unchanged.

For manual import, install Python's `numpy` and `Pillow`, then run one of these
commands. Archive extraction uses Windows `tar.exe` or UnRAR:

```powershell
python tools/import_pool.py --game-dir "D:\games\Counter-Strike WaRzOnE" --download
# Alternatively, use the extracted original BSP:
python tools/import_pool.py --game-dir "path\to\Counter-Strike" --bsp "path\to\maps\fy_pool_day.bsp"
```

Restart the game after importing. Without the optional local assets, Pool Day
is hidden from the map selector and a LAN join requesting it fails with a
missing-map message. All players need the map installed and matching game
builds. Old map IDs remain unchanged. Dust II's existing assets remain intact.

The original BSP has two absent texture entries. Four narrow bench-trim faces
reference one of them; their geometry is retained with a neutral dark fallback.
Those four faces are explicitly recorded in `provenance.json`; they are not
claimed to contain recovered source pixels.

`assets/maps/pool_day/` holds local `world.bin`, `surfaces.bin`, two atlases,
`sky.png`, provenance, source-to-vertex audit and attribution. The source BSP
is not edited. The published importer is also usable with an independently
obtained original copy.

## Validation commands

```powershell
.\build.ps1 -Out build_pool_review -MaxJobs 3
.\tools\run-headless-tests.ps1 -Build build_pool_review -Label pool -Suites @('pool-test','sirocco-test','traveltest','nettest','pvptest')
.\tools\run-headless-tests.ps1 -Build build_pool_review -Label pool-lan -Environment @{MW4_PVP_TEST_MAP='pool_day'} -Suites @('pvp-nettest','evolution-nettest')
.\tools\capture-pool.ps1 -Build build_pool_review
```

Native screenshots use a fixed simulation timestep and are visual checks, not
frame-rate benchmarks. Loopback UDP tests use real sockets on one PC; they do
not establish behavior on separate physical LAN computers.

## Source verification

`tools/verify_pool_import.py` independently parses the original BSP and output
binaries without using the converter or its vertex-audit file. The actual run
verified all 9,103 vertices at float32 precision, 1,958 source faces, 5,187
triangles, every UV, 87,204 palette/lightmap samples, 27 water faces at 190/255
alpha, 175 shower-glass faces at 130/255 alpha, all six initial door poses and
six sky faces. The four missing-source-texture fallback faces are checked
explicitly. The original BSP remained unchanged.

The default Dust II conversion was also rerun: its world binary, three atlases,
sky and provenance JSON are byte-identical to the existing tracked files.
Reports are in the local `build_pool_review/` directory.

## Native validation — 15 November 2026

The Windows build completed successfully. The delivery executable is
`build_pool_review/Breach.exe`; its engine SHA256 is
`5BA3B98B950E86E7B06218FA8A66544AA1713D248361A5619D91DD372932050E`.

| Check actually run | Result |
|---|---|
| Original Pool geometry, spawns, navigation, collision, ballistics and swimming | 37 passed |
| Existing Dust II geometry and movement | 31 passed |
| Dry traversal and swimming regressions | 54 passed |
| Menu navigation and isolated LAN setup | 47 passed |
| Human PvP over real UDP on Pool Day | 76 passed |
| Complete twenty-stage Evolution match over real UDP on Pool Day | 139 passed |
| Network protocol and unavailable-map paths | 79 passed with assets installed; 79 passed in an asset-free directory |
| Ballistic cover across the registered maps | 143 passed |
| Final Castel deployment checks | 45 passed |
| Final player-recovery checks | 8 passed |
| Final map-wide sweep | 409 passing checks; six reproduced pre-existing Palace/Train failures |

Pool tests drive the actual player movement path to swim, dive, regain air and
climb onto the original rim. They also walk both side passages and test all
six door hulls against their rendered meshes. The primary opposing LAN starts
use two sheltered original spawn locations; none of the 32 source positions
or the full PvP candidate lists were moved.

The UDP fixtures exercise real attacks, deaths, respawn delays, duplicate and
stale packets, reconnection, all twenty Evolution stages, the final Katana kill,
late joins, rematches and finalist disconnects. Rematch diagnostics demonstrated
that map rebuilding deferred the clients' first authoritative snapshot by one
update; the fixture now waits for that snapshot rather than assuming loading
finishes within 450 milliseconds. No production synchronization workaround was
introduced. Missing-map tests actually refused map 27 through host creation,
WELCOME, LCFG, NM, PN and PV paths without queuing gameplay.

Eight native 1280x720 views were captured and visually inspected: main pool,
both locker rooms, shallow pool, underwater, overhead, east glass and stall
doors. The first views exposed coincident water/wall depth fighting. A small
water-only depth bias removed the bands while preserving the source geometry
and glass rendering. The verified captures and manifest are in
`build_pool_capture/`, using engine SHA256
`B7F56C655B522C010BA73BCA8726C13F823993F24D660CBDA05BB77452E8AE06`.
The delivery rebuild changes only the primary LAN spawn selection and test
fixtures; rendering and map assets are identical to that captured build.

The full `--alltests` run logged 4,310 passing checks and returned nonzero:
**43 of 46 suites passed**. The remaining failures were Zombie T46's existing
25 ms CPU budget (35.583 ms worst update), a Castel fixture colliding with an
already running game's UDP port, and a recovery fixture assuming a fixed number
of simulation samples fit into a short wall-clock window. The latter two
fixtures were corrected without changing gameplay assertions or production
logic, then passed their focused runs above. The complete suite was not rerun
after those fixture corrections; a clean full-suite pass is not claimed.

The map sweep also identified existing Palace spawn/navigation/sightline checks
and a Train objective-layout check. All six failures were reproduced unchanged
with the previous review executable, SHA256
`728E2882062D3D263905B45ECFDF4CC8DE5D325E16450F188911340A8926C67D`.
Its isolated baseline report is in `build_pool_baseline/`. Those older layout
issues and the Zombie timing limit remain unresolved by this map import.

Per-run logs and binary hashes are retained in the headless-test manifests.
Testing did not include separate physical LAN computers, human multiplayer
sessions or frame-rate benchmarks. Original door interactions and Counter-Strike
entity scripts remain outside this geometry import, as described above.
