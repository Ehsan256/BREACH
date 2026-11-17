# Classic Counter-Strike 1.6 AK-47 import

The AK-47 can use the actual weapon mesh and palette textures from a local
Counter-Strike 1.6 `cstrike/models/v_ak47.mdl`. The converter extracts the weapon
bodygroup and leaves the original arm meshes out. BREACH's articulated hands,
right-click aiming and weapon presentation then operate the imported gun.

The original model and converted assets are not included in the repository.
They are proprietary game content; this change provides a local importer,
not a redistribution license or a download of Counter-Strike files. A build
without a compatible local model remains playable with the existing AK.

## Installation

Run `build.bat` normally. The build reuses a validated import or checks common
local Counter-Strike installation directories. If no model is found, it
prints a notice and continues with the existing AK. There is no game-asset
download. The importer needs Python 3.9 or newer; if unavailable, setup obtains
a checksum-verified private Python runtime without modifying the system PATH.
An incompatible automatically discovered model on a fresh checkout also emits
a warning and leaves the existing AK available. Explicit import requests and
damaged existing import caches still report errors rather than hiding them.

To select an installation explicitly, run either:

```powershell
.\install-cs16-ak.ps1 -GameDir 'D:\Games\Counter-Strike'
.\install-cs16-ak.ps1 -Model 'D:\Games\Counter-Strike\cstrike\models\v_ak47.mdl'
```

`install-cs16-ak.bat` accepts the same arguments. `BREACH_CS16_DIR` and
`BREACH_CS16_AK_MODEL` also select the local source. Setup copies the generated
pack into the default `build` folder when it exists; use `-BuildDir <folder>`
for another review build. The installer also ships beside the executable for
local installation without recompiling. Restart the game after importing.

Generated files live in the ignored `assets/weapons/cs16_ak47` directory.
`-CheckOnly` validates headers and provenance hashes; `-Force` converts again.
An explicit missing or unsupported source fails clearly without replacing
a previous valid import. The runtime independently bounds and validates mesh
data and texture dimensions before accepting the whole asset.

## Appearance and handling

- Original textured receiver, wood furniture, curved magazine and bolt. The
  stock finish uses the source atlas; selectable camouflage remains available.
- Right-click raises the original rear notch and front post onto the aim axis.
  Hold and toggle aiming preferences work. Stock irons have no scope mask;
  optional optics keep the existing attachment controls and use a supported
  receiver mount.
- The magazine rocks off its front lug and back into the catch. An empty reload
  pulls and releases the charging handle; a tactical reload leaves it alone.
- The bolt cycles during automatic fire, with dedicated recoil, sprint-ready,
  equip and inspection motions. The closed-bolt AK does not lock back empty.
- The same model, texture, magazine and bolt are used in first person, remote
  player rendering, replays, armory previews, inventory icons and dropped mags.
  Existing network presentation fields carry the animation; packet layouts
  are unchanged.

Balance remains 37 base damage, 600 RPM, 30 rounds, a 2.35-second tactical
reload and a 2.75-second empty reload. Existing armor, falloff, attachment,
upgrade and game-mode rules still apply.
The stock reload commits ammunition at 1.880 seconds with or without imported
assets, so the cosmetic installation cannot change reload-cancel outcomes.

## Source used for local review

The available local `v_ak47.mdl` is GoldSrc IDST version 10, 295,128 bytes,
SHA-256 `6eb08a5e76210712ad787949e244fd57346b1836a7462f3a436976126e270fa3`.
Its weapon contains 258 source vertices, 454 triangles and eight palette
textures totaling 114,688 texels. All weapon triangles and original palette
texels are preserved. UV splits produce 673 runtime vertices; magazine and
bolt geometry are separate movable parts. Two collapsed triangles present
in the source are retained. A rigid axis conversion, uniform scale and slight
rigid pitch align the model with BREACH's coordinate and sight conventions.

The atlas is 1024 by 512 with padded texture regions. The source's original
animation clips are not retargeted: new animation tracks drive BREACH's hands
and the extracted moving parts. No generated image is substituted for geometry.
The source installation's authenticity as an unmodified official release has
not been independently established. Other heavily modified MDLs may fail the
strict format/texture checks and require compatible source files.

## Reproducing validation

Use an isolated build directory so tests leave normal player settings alone.

```powershell
python tools/test_cs16_ak_import.py --source '<local v_ak47.mdl>'
.\tools\test-classic-ak-setup.ps1 -Model '<local v_ak47.mdl>'
.\tools\run-headless-tests.ps1 -Build <folder> -Label ak -Suites classic-ak-test,classic-ak-assets-test,hands-test -Environment @{MW4_REQUIRE_CLASSIC_AK='1'}
.\tools\run-headless-tests.ps1 -Build <folder> -Label regression -Suites alltests
.\tools\capture-classic-ak.ps1 -Build <folder>
```

Importer and native parser tests include synthetic fixtures usable without
external game content. The imported-asset checks explicitly skip when absent,
or fail when `MW4_REQUIRE_CLASSIC_AK=1`. Native handling tests drive the normal
mouse, firing, reload and pose code. The capture helper uses the actual OpenGL
renderer on a private inactive desktop; frozen poses supplement animation
tests and are not performance benchmarks. Its remote view uses real loopback
UDP reception through the game's multiplayer presentation path.

## Validation on 17 November 2026

- Windows release build completed with the locally imported model installed.
- Importer: **15/15 tests passed** using the actual local source, including
  all original weapon texels and malformed input cases. The source-free run
  passes 12 tests and explicitly skips the three original-asset checks.
- Setup: **15/15 tests passed**, covering explicit import, paths with spaces,
  build sync, cache repair, missing source, optional incompatible source and
  preserved hard errors for explicit or corrupt-cache requests. Seven extra
  ad hoc size/dimension/PNG boundary checks also passed.
- Final native AK handling: **27/27 passed**. Real right-mouse hold/toggle
  input, hitscan damage, 600 RPM automatic fire, stock/attachment alignment,
  reload commits and cancellation, fixed-length arm contacts, recoil and
  first/third-person moving parts passed. The 1.880-second commitment boundary
  is checked immediately before and after the event.
- Final asset parser: **20/20 passed**. Final hands **201/201**, reload
  **296/296**, and armory **169/169** checks passed.
- Final broad `--alltests`: **53/53 suites passed, 4,549 checks passed**,
  including PvP networking, Evolution, Extraction, Zombie, Hunt, WWII, Castel,
  Train, collision, inventory and the new AK suites.
- The separate two-player `--deagle-nettest` regression passed **20/20** on
  the final engine, preserving the previous pistol's authoritative damage,
  respawn, reload and network presentation behavior.
- With local imports disabled, the native AK suite passed **12/12** checks
  and explicitly skipped imported-geometry checks. Original fallback rendering
  was also exercised in the actual renderer.
- **14 final-build renderer captures passed and were visually inspected**:
  hip, stock irons, red dot, both inspections, magazine removal/seating,
  charging/release, tactical reload, suppressed ADS, fallback, firing and
  a remote player received over loopback UDP. The broader reload angle exposes
  the original receiver and moving parts without hiding them behind the stock.

Final engine SHA-256:
`A38AFF2F42D87EBBEFABDDB135D6568FDC773F2E5501C52DFE5ACB93F45DA342`.

The local playable build is `build_classic_ak_review/Breach.exe` in the main
checkout. Its `validation` directory contains native logs, manifests and
captures. Network checks use actual UDP on one PC; separate physical LAN PCs
have not been tested. Existing sound playback was not auditioned by ear.
Original CS1.6 files and the converted pack are local assets, not PR contents;
another PC needs a compatible local import to see the same replacement.
