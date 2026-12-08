# Shape Shifter

Choose **SHAPE SHIFTER** in **Settings → Choose Your Infected** (the tenth
portrait, shortcut **0**). Monster form has 125 base HP and 45-damage claws.

- Press **G** to copy the nearest living human's operator, name, held weapon,
  attachments and carried weapons. Distance and walls do not prevent copying.
  The disguise is a snapshot of that survivor, rather than a changing mirror.
- Press **G** again to reveal the monster and use normal claw attacks. There
  are no charges, duration limit or recharge. Each transformation takes 350 ms;
  attack input is cancelled during that transition.
- A disguised player moves at **120% of normal human speed** with the copied
  weapon's normal movement profile. Position, momentum and camera aim persist.
- The decoy gun cannot fire. Claws, lunges and other damage requests are also
  rejected by the host while disguised. Human equipment remains unavailable.
- Nearby humans hear positional monster breathing within **seven metres**.
  Thin red parasite veins cling to both sides of the copied gun's receiver.
  The disguise uses the actual human models, including their hands and gear.
- The disguised player remains infected for damage, scoring and victory rules.
  Humans can shoot her normally. Her copied nameplate appears friendly to humans;
  infected allies retain her actual identity. The scoreboard retains real teams.
- Death, redeployment and a new round clear the disguise and restore the owner's
  weapon configuration. A copied survivor dying or leaving does not break an
  existing disguise. No living survivor means no new disguise can be acquired.

## Networking

The existing authenticated `MI IF` action **D** carries a monotonic request ID.
The host selects the living source and snapshots its canonical appearance; the
client cannot supply another skin, weapon or target identity. Duplicate and
out-of-order requests do not toggle twice. Life and round stamps reject stale
requests. The existing reliable PvP snapshot carries the confirmed state.

Protocol **91**, snapshot **IF21**: all LAN players must update together.
Existing class IDs 0–8 are unchanged. Mind Controller retains its two-second
effect and forty-second recharge.

## Assets

The [original generated reference](../assets/extraction/creatures/textures/shape_shifter_body.png)
is preserved unchanged; [reference.json](../tools/infected_shifter/reference.json)
records the exact prompt and tool. It supplies the character design and UV
material. It is not an automatic image-to-3D conversion or a flat facial card.

[build_shifter.py](../tools/infected_shifter/build_shifter.py) sculpts the existing
CC0 MakeHuman connected anatomy into a slender female silhouette, with a
continuous head/neck, swept hair, torn coat panels and small emissive neck veins.
Seventeen fixed-length bones drive idle, walk, run, claw attack, morph and death
animations baked into `shape_shifter.bwm`. The editable Blender source is included.
The mesh has 10,465 vertices and 17,882 triangles, within the existing importer
budget. The renderer uses the original projected texture, rough cloth/skin
materials and restrained red emission; it adds no real-time point lights.

Base mesh/weights provenance and CC0 terms are already in
`tools/infected_bodies/source/provenance.json` and
`assets/operators/MAKEHUMAN_CC0.txt`. The breathing cue reuses the existing
`assets/infection/audio/zombies/breath.wav` recording through the spatial voice
channel. No new third-party download is required.

## Validation commands

```powershell
./build.ps1 -Out build_melee_review -MaxJobs 8 -SkipOptionalMaps
./tools/run-headless-tests.ps1 -Build build_melee_review -Label shifter -Suites infection-shifter-test
./tools/capture-infection.ps1 -Build build_melee_review -Maps 3 -View shifter
./tools/capture-infection.ps1 -Build build_melee_review -Maps 3 -View shifter-fp
./tools/capture-infection.ps1 -Build build_melee_review -Maps 3 -View shifter-gameplay -Frames 240
```

The native suite uses three real localhost UDP peers and the actual input,
movement, damage, audio mixer, snapshot and character importer paths. Render
fixtures run the game renderer on a private desktop. These checks do not replace
a playtest on separate LAN PCs.

## Verified on 8 December 2026

The review build completed successfully. **675 checks passed, zero failed**:

| Suite | Passed |
| --- | ---: |
| Shape Shifter (three real localhost UDP peers) | 56 |
| Core Infected | 176 |
| Infected loadouts | 33 |
| Screamer | 35 |
| Harpy | 32 |
| Mind Controller | 64 |
| Melee regression | 34 |
| Loadouts | 73 |
| PvP networking | 172 |

The Shape Shifter suite includes 15% packet loss and 25% duplication, copying
all four operators, host and client activation, 65 seconds without disguise
expiry, death/redeployment/round cleanup, malformed snapshots, real offline
breathing audio and a fragmented eight-player snapshot (1,989 bytes). Actual
walking speeds measured 5.300 m/s for a human and 6.360 m/s while disguised.

Native rendered captures were inspected for the monster's front, side and back,
Ghost, Price, Soap and Farah disguises, the copied gun in first/third person and
the ten-card selection menu. The rendered input fixture also confirmed **G →
inert disguise → G → connected animated claw**, with target health **125 → 80**.
An initial fixture reset the target's health every frame; that fixture error
was corrected before recording the successful combat check.

Engine SHA-256: `cbaf02c5e357a73dbe0c66cde9ffc91c84e62b39dc7709299f969788cca91944`.
Character SHA-256: `7296303f831e56204626c6fdcc07dd858cee1b9ee923794c3eaa2bd743b399df`.
Detailed logs and capture manifests are in the ignored `build_melee_review`
folder. Separate physical LAN computers were not available for testing.
