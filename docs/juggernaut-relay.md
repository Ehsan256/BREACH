# Juggernaut Relay

Choose **JUGGERNAUT RELAY** from the main menu, pick a compatible arena, and play
with offline bots or host/join the existing LAN lobby. Pool Day and Wooden Palace
are supported when their map assets are installed. The Train's dedicated layout
is excluded. At least two spawned participants are needed; bots count.

## Rules and controls

- The round lasts five minutes of active match time. The clock pauses when fewer
  than two participants remain, and a lone player cannot earn points.
- One living player becomes the Juggernaut. Each complete second of ownership
  earns **one point**, including the brief acquisition shield. The fractional
  second resets when ownership changes.
- Defeating the Juggernaut earns **25 points** and transfers the role to the
  living killer. Defending against challengers increases the kill count but
  grants no points. Assists and care packages do not add match points.
- Challengers are temporary allies. The role transfer immediately changes who
  is friendly; scores remain individual. Existing explicitly enabled friendly
  fire and C130 friendly/self damage still apply.
- A suicide, environmental death or disconnect selects an eligible living
  replacement, preferring players with fewer previous turns. A deployed weapon
  may earn a takedown after its owner dies, but a dead player cannot receive the
  role. If everyone is dead, ownership resumes after respawns.
- Players automatically respawn as challengers after **two seconds**. The most
  points at timeout wins; equal top scores produce a draw. A rematch resets all
  points, kills, ownership and equipment. A late join preserves the running round.

Both roles can select any of the **27 weapons** in the current registry,
including the six WWII weapons, four operator weapons, RPG-7 and six Evolution
additions. Use the weapon menu or the mouse wheel to select the full roster.
Normal ammunition, magazines, reloads and compatible weapon builds still apply.

The three equipped gadget slots can be chosen from all **ten** existing gadgets:
frag, flash, smoke, recon drone, air support, C130, anti-air, sentry, DShK and decoy.
Use the normal gadget selector and **G** to deploy the selected equipment. The
death-screen gadget picker remains available; the next life uses the selected
kit. Normal charges, cooldowns, anti-air destruction and equipment limits remain
in effect. Taking the Juggernaut role does not refill ammunition or gadgets.

The Juggernaut receives `600 + 200 × (participants − 2)` health, capped at **2,400**,
plus **150 armor** and **0.75 seconds** of acquisition protection. Health is scaled
when the role is granted; arrivals never heal the current owner. Firing ends
protection through the normal combat rules. A living player who loses the role
when the lobby becomes too small returns to ordinary health/armor limits.

The HUD marks the current owner, armor integrity, individual points, remaining
time and role changes. The Juggernaut has a visible armor silhouette. Movement,
collisions, hitboxes and current weapons retain their normal gameplay behavior.

## Implementation

`PVP_JUGGERNAUT` is appended to the existing mode IDs. `PvpMatch` owns scoring,
ownership, role grants, allegiance, spawn timing and the result. Individual
standings share the existing summary and rematch flow; `sameSide` expresses the
temporary challenger alliance. Maps with FFA spawn data register the mode using
the established map registry and spawn selector.

LAN uses the existing host authority and **protocol 42**. The bounded, versioned
`PV ... JG 1` extension carries owner ID, role-event sequence and granted maximum
health. Existing `PH` messages carry actual health and armor; snapshots never
heal players. Role changes preserve player life IDs and equipment. Their events
update temporary teams and publish the role alongside authoritative vitals;
health validation permits the mode's maximum during packet reordering. Old role
events and duplicate deaths cannot grant another reward.

The dedicated armory policy accepts the complete registered arsenal while still
rejecting invalid weapons and incompatible attachments. Other modes keep their
existing roster restrictions. No external assets or additional network stack
are required.

## Validation — 16 November 2026

The Windows review build completed. The final engine SHA256 is
`453F2EA46B1E82B2A0C578BA5EF40D7FA0FBB95BD80DDC990FA5952C2DC4E8F9`.

| Native suite | Passed | Failed |
| --- | ---: | ---: |
| Relay rules (`--juggernaut-test`) | 66 | 0 |
| Game integration (`--juggernaut-game-test`) | 24 | 0 |
| Localhost UDP (`--juggernaut-nettest`) | 28 | 0 |
| Network protocol (`--nettest`) | 79 | 0 |

The UDP suite runs a host and two actual socket-connected Game peers. It covers
lobby configuration, late joins, both directions of weapon damage, reordered
health/role messages, corpse-hit replay, role transfers, automatic respawns,
retained/disconnected players, timer results and rematches. Weapon checks cover
the entire selectable registry and actual modern, WWII, Evolution and signature
weapon damage. Gadget checks include C130 launch, recon drone, decoy deployment,
saved kit selection and smoke/flash replenishment.

The broad `--alltests` run passed **51 of 52 suites**, with 4,589 passing checks.
That run preceded the final presentation-only change and test-fixture correction.
The Zombie suite failed its navigation and wall-time stress checks; the suite
was not reported as passing. A separate comparison used the archived pre-change
engine `0BC124D499A33FDD50CF20146F32FCFB6005ACF300325ABDABC9ED7A3E738C1C`
on the same SSD and unchanged assets:

- Baseline Zombie run: 123 passed, 2 failed, both frozen-navigation checks.
- Feature-build standalone Zombie run (engine `FBAB1FC356EABB2EBEA560BE8DDE90AFEDC5A1CE6C1BD81ADBA7C6858F1F81B7`):
  124 passed, 1 failed, a 76.4 ms wall-time sample;
  no frozen zombies. Its low CPU-cycle count suggests scheduling delay, but that
  is an inference. The timing failure was not reproduced on the baseline and
  remains an unresolved validation limitation.

Seven native rendered captures were inspected on the final engine: front and
rear armor, owner HUD, damaged health, scoreboard, and both stages of a kill /
role transfer. The elimination card plays first; the handover banner follows
without overlapping it. These deterministic in-engine scenes use real player
rendering and damage paths; they are not human multiplayer sessions or FPS
benchmarks.

The final dedicated manifest is `headless-juggernaut-release.json`. Regression,
comparison and capture logs are retained in the review build's `validation`
folder. Capture manifests pin the executable to the final engine hash.

No separate physical computers or real LAN latency were tested. Localhost UDP
verification does not establish performance under real network loss or latency.
