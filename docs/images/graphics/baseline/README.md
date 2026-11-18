# Graphics overhaul reference captures

Baseline collected on 2026-11-15 in the `graphics-overhaul` worktree. These are
reference images of the existing renderer, not an upgraded art pass.

`captures.json` indexes 24 poses at LOW / MEDIUM / HIGH / ULTRA (96 PNGs), with
exact arguments, environment, engine/config hashes and relative artifact names.
Images are 1280x720; scales are 0.75 / 0.85 / 1 / 1. The `d2` prefix means Desert
Outpost, map 2. Map-wide player / field / overview poses cover maps 0..4. Player
views include the weapon; freecam retains the current HUD/viewmodel limitation.
Scales are requested values; LOW's existing direct-render path ignores 0.75 and
uses the native viewport because post processing is disabled.
The close-up enemy lineup uses `--face 0`. The explosion uses the existing
`MW4_FXTEST=explode` hook and is captured six frames after detonation, about 0.1 s
at the fixed 1/60 s screenshot step.

The former yaw calculation pointed away from its target and integer overloads
rounded pitch to zero. All tiers, including the previous Medium captures, were
recaptured with corrected camera directions. The oasis eye is above the nearby
cover, and the fort pose now aims at the fort's actual coordinates.
Night Depot's field view clears the spawn-plaza truck. Breach Tower's field and
overview views stay inside the double-height atrium instead of its walls/roof.

## Reproduce

From the repository root in PowerShell, after building:

```powershell
& ./tools/capture-graphics.ps1 -Build build -OutDir docs/images/graphics/baseline -Tiers Low,Medium,High,Ultra
& ./tools/review-graphics.ps1 -Captures docs/images/graphics/baseline
& ./tools/bench-graphics.ps1 -Build build -Runs 1
& ./tools/audit-materials.ps1
```

The capture harness merges pose/tier entries and saves the manifest after every
shot. Use `-Only d2-oasis,d2-rocks` for subsets and `-Resolution 1920x1080` for the
material acceptance images required in later phases. The native geometry CSV is
refreshed by `--alltests`; the audit script adds provenance and channel metadata.

Captures used an isolated `build_graphics_probe` copy of the new engine and the
same `breach.cfg` as `build`, while headless tests used `build`. Private desktops
never become the user's active desktop. Only this worktree was written.
The subsequent GPU synchronization/raw-clock fix affects benchmark/statistics
paths only; capture and benchmark engine hashes are recorded separately.

## Validation gate

The build passes. The first full `--alltests --mute` run passes **44/46 suites**;
the final rerun passes **43/46**, additionally reporting one T44 zombie horde
movement assertion on map 0. `pvptest` and `pvpnettest` consistently fail on
existing reconnect/spawn authority assertions. Rebuilding the HEAD versions of
all four modified implementations, linking against unchanged objects, and
repeating both PvP suites reproduces their failures. See `validation.txt` for
the comparison and the additional horde-audit failure. No gameplay/network
repair is included in this graphics checkpoint; the green-test phase gate
remains open.
The zombie suite passes standalone in both reference and current builds; its
full-suite movement failure remains an intermittent/integration issue.

The Intel UHD 730 driver reports neither NVX nor ATI memory-info extensions.
Resident VRAM is therefore unavailable. Logged upload bytes include mips but are
not live memory usage. See [PERF.md](../../../PERF.md) for measured timings and their load
conditions. Do not use screenshot FPS: screenshots force a simulation timestep.

## Visual weaknesses to carry into the Desert Outpost slice

- Ground, wall and rock textures visibly repeat and reuse unrelated material
  sets. The plateau remains a rounded box. The oasis water is a flat tinted disk.
- Palms use flat fronds; bushes remain ellipsoid clusters. Bark, leaves, grass
  and actual rock materials/geometry are still missing.
- Weather overlays become conspicuous at higher tiers, especially the bright
  dust spots. Existing fog flattens long views. Neither is an overhaul result.
- Weapons and characters retain procedural geometry and existing presentation.
  Explosion sprites remain simple and lack the proposed smoke/depth treatment.
- The HUD, wave banner and viewmodel obscure part of the scene in freecam.
  Keep matching fixtures for comparisons; later clean art-review captures need
  a dedicated presentation toggle.

Per-pose visual review is recorded in `visual-review.csv` after inspecting the
contact sheets and representative full-size PNGs. A useful baseline can show
these weaknesses; it is not a material/foliage quality acceptance.
