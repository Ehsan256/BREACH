# Desert Eagle overhaul

The .50 pistol has a faceted stainless-steel barrel and frame, black checkered
grips, a recessed muzzle and a clear rear sight notch. The barrel and front
sight stay fixed while the rear slide reciprocates. Brushed normal maps and
specular materials are shared by the first-person model, other players, the
armory preview and dropped magazines. Existing camouflage remains selectable.

## Handling and balance

| Property | Stock configuration |
| --- | --- |
| Magazine | 7 rounds |
| Fire mode | Semi-automatic |
| Maximum fire rate | 180 RPM (one shot every 0.333 seconds) |
| Torso damage | 75 inside 18 metres |
| Head multiplier | 2x |
| Long-range falloff | Gradually reaches 60% at 75 metres |
| Tactical reload | 1.95 seconds |
| Empty reload | 2.29 seconds, including slide release |

Armor, attachments, upgrades and existing mode rules still apply. The pistol
has a heavier kick with a controlled return, its own high-ready and equip
motions, and an inspection that shows both sides. Empty reloads strip the
magazine, seat the replacement and release the locked slide. Ammunition is
committed at the existing reload event, so interrupting a reload cannot grant
extra rounds. Shot and reload sounds use existing licensed game sounds.

Empty-slide state is included in the existing network and replay presentation
flags. No packet layout changes or new network protocol are introduced.

## Reproducing checks

Build from the feature branch with `build.bat`, or use `build.ps1 -Out <folder>`.
Use an isolated output directory for tests so player settings stay separate.

```powershell
.\tools\run-headless-tests.ps1 -Build <folder> -Label eagle -Suites deagle-test,deagle-nettest
.\tools\run-headless-tests.ps1 -Build <folder> -Label regression -Suites alltests
.\tools\capture-desert-eagle.ps1 -Build <folder>
```

The dedicated tests drive real hitscan and trigger/reload input. The network
test creates two actual game instances communicating over loopback UDP and
checks damage, kills, respawns, reloads and empty-slide presentation in both
directions. The capture script runs the actual OpenGL renderer on a private
desktop and saves images plus a manifest identifying the tested engine binary.
Frozen inspection and reload poses supplement the continuous animation tests;
capture timings are not frame-rate benchmarks.

## Validation on 16 November 2026

- Release build completed with the normal Windows build script and packaged
  runtime assets, including the locally installed optional Pool Day map.
- Final `--deagle-test`: **18/18 passed**. Actual hitscan measured 75 torso,
  150 head and 63.511 torso damage at 40 metres. Repeated input at 240 Hz gave
  a 0.3375-second interval; holding the trigger fired only once. Reloads,
  interrupted reloads, arm contacts, recoil recovery and cancel-then-fire
  slide movement passed.
- Final `--deagle-nettest`: **20/20 passed** over real two-player loopback UDP.
  Host and client shots produced matching health and kill outcomes. Damage
  flash, directional feedback, the authoritative hitmarker, delayed respawns,
  reload ammunition, remote slide lock/release and replay state passed.
- Final `--hands-test`: **201/201 passed** after the last inspection-angle fix.
- **11 final-engine renderer captures passed and were visually inspected**:
  hip, iron sights, red dot, both inspection sides, magazine removal/seating,
  slide release, empty lockback, firing and a real UDP remote-player view.
- Broad `--alltests`: **50/51 suites passed, 4,501 checks passed**. The only
  failed check was the existing Zombie T46 map-4 wave-25 soak timing threshold:
  worst update 46.846 ms, with zero frozen zombies. Weapon/reload, hands, PvP,
  networking, Extraction, Hunt, WWII, Castel, Train and other suites passed.
  This run preceded the last inspection-angle adjustment and test-only HUD
  assertion correction; the three focused suites above were repeated afterward.

Final engine SHA-256:
`9DD6ADAD2927CA5D1CCA05619249F16E8A20D86467C7B755E7B570C3848BEC9B`.
The broad-run engine was
`B06702B6558BC00B6E3CFEEF948AFEAF4E59107BFDB80129692777E13404ADA0`.

The playable review build is `build_desert_eagle_review/Breach.exe` in the
main checkout. Its `validation` folder contains the native logs, manifests
and renderer captures. Networking was tested locally through actual UDP,
not across separate physical PCs. Recorded sound playback was not auditioned
by ear. No new downloaded assets are required.
