# Shape Shifter

Choose **SHAPE SHIFTER** in **Settings → Choose Your Infected** (the tenth
portrait, shortcut **0**). Monster form has 125 base HP and 45-damage claws.

- Press **G** to copy the nearest living human's operator, name, held weapon,
  attachments and carried weapons. Distance and walls do not prevent copying.
  The disguise is a snapshot of that survivor, rather than a changing mirror.
- When only **one human remains**, copy another connected infected player's
  original human operator, name and equipment instead. Prefer living infected;
  a respawning teammate is also valid. In a two-player match, use the Shape
  Shifter's own human identity. Never copy the lone survivor.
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
  infected allies retain her actual identity.
- The last survivor's **Tab scoreboard glitches** while this special disguise
  is active: the borrowed identity appears as a living human, and the roster
  and HUD show **two survivors**. Several disguised mimics still fabricate only
  one additional survivor. Infected players see the real roster. Revealing,
  death and round end remove the effect; scoring and victory always use the
  true teams and survivor count.
- While disguised, her HUD says **YOU ARE MIMICKING <copied player name>**. A
  missing transport name falls back to that player's known roster identity. It
  never substitutes an unrelated player's name. Humans pinging her get an ordinary
  location marker, rather than a red enemy pin; revealing restores enemy marking.
- Death, redeployment and a new round clear the disguise and restore the owner's
  weapon configuration. A copied survivor dying or leaving does not break an
  existing disguise. No living survivor means no new disguise can be acquired.

## Networking

The existing authenticated `MI IF` action **D** carries a monotonic request ID.
The host selects the source and snapshots its canonical appearance; the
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
./tools/capture-infection.ps1 -Build build_melee_review -Maps 3 -View shifter-ping
./tools/capture-infection.ps1 -Build build_melee_review -Maps 3 -View shifter-gameplay -Frames 240
./tools/capture-infection.ps1 -Build build_melee_review -Maps 3 -View shifter-last-tab
./tools/capture-infection.ps1 -Build build_melee_review -Maps 3 -View shifter-last-glitch
./tools/capture-infection.ps1 -Build build_melee_review -Maps 3 -View shifter-last-owner-tab
./tools/capture-infection.ps1 -Build build_melee_review -Maps 3 -View shifter-last-reveal
```

The native suite uses three real localhost UDP peers and the actual input,
movement, damage, audio mixer, snapshot and character importer paths. Render
fixtures run the game renderer on a private desktop. These checks do not replace
a playtest on separate LAN PCs.

## Initial model integration verified on 8 December 2026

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

## Held jumping and disguise identity fixes

Holding **Space** now requests another jump on each landing. Releasing stops
the chain. Tap buffering, jump height, grounded/rooted checks and air-speed
limits remain in place, including for humans and disguised Shape Shifters.

Human squad pings now classify the visible disguise rather than its real team.
Previously placed enemy pins also use an ordinary location marker when a
disguised body is at that location; world markers, compass and minimap agree.
Joining a session resets old ping epochs, and accepting the host epoch preserves
the connection generation so clients retain subsequent markers.

Names use the captured survivor identity, with the known roster name as a
fallback when the transport record still contains `PLAYER`. Late roster data can
repair that placeholder without changing which human was copied. The nameplate
and the owner's **YOU ARE MIMICKING** message use the same identity.

Native rendered captures on the Night Depot map confirmed a blue
`CAPTAIN_MASON / SURVIVOR` nameplate with a cyan location pin, and the owner HUD
reading `YOU ARE MIMICKING CAPTAIN_MASON` above the inert copied weapon.

Final build validation on 8 December 2026, with diagnostic tracing disabled:

| Suite | Passed | Failed |
| --- | ---: | ---: |
| Shape Shifter, three localhost UDP peers | 70 | 0 |
| Movement, including held jumps at 30/60/144 FPS | 66 | 0 |
| Squad markers and UDP delivery | 28 | 0 |

Broader checks during this change also passed: core Infected (176), Rocket Riot
movement (24), melee regression (34), and PvP networking (172). Earlier failing
marker tests were resolved before the final run. Multiplayer verification used
real localhost UDP, including loss/duplication; separate physical LAN PCs were
not available.

Final engine SHA-256:
`90b716d6fb3975d496a525db4b8da42ee83f06f8dd2aca32f57c3a31462ec91a`.
The final test manifest is `build_melee_review/headless-bunny-identity-release.json`;
the rendered screenshots and their manifests are in `infection-captures` there.

## Last-survivor deception verified on 8 December 2026

The host chooses the infected source and sends its identity through the existing
disguise snapshot. Only the last human projects that identity into the survivor
roster. Reconnecting/departed sources use the caster's row without duplicating
the name; multiple active mimics still add only one apparent human. The normal
last-survivor notice is hidden during the illusion. No rules read this projection.

The final review build passed **296 checks, zero failures**:

| Suite | Passed |
| --- | ---: |
| Shape Shifter, three real localhost UDP peers | 92 |
| Core Infected | 176 |
| Squad markers and UDP delivery | 28 |

The new cases cover host/client ownership, 15% packet loss and 25% duplication,
two-player fallback, several mimics, reconnect/departure, reveal/death cleanup,
unchanged health/score, and both real victory conditions. The broader PvP
networking suite also passed all 172 checks earlier in this change.

Rendered Night Depot captures verified the false two-human roster, its chromatic
glitch burst, the infected owner's truthful roster, and restoration after reveal.
The glitch stays within the panel and leaves health and other HUD elements visible.
An initial audio-loading stall in the single-process test fixture was fixed by
preloading before connecting peers. Render stand-ins also receive fixture-only
heartbeats; these are not a substitute for the real UDP tests. Separate physical
LAN PCs were not available.

Engine SHA-256:
`2d62beba32ff3d67ea758364112d73eda2b829b5cf2f7fa377d7980dc8c00ffa`.
Tests: `build_melee_review/headless-shifter-last-survivor-final.json`.
Screenshots and manifests: `build_melee_review/infection-captures/*shifter-last*`.
