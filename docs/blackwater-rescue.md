# Blackwater rescue and medical supplies

Blackwater has three player states: active, downed, and permanently eliminated. Lethal damage starts a host-owned twenty-second bleed-out countdown. Holding F near a casualty takes four seconds and pauses that countdown while the rescue remains valid. A rescue started before expiry can finish after the original twenty seconds. Already eliminated players cannot be rescued. Interrupting the hold, leaving range, moving away from the rescue position, losing line of sight, disconnecting, or being downed cancels the attempt. Cancellation resumes the saved remaining bleed-out time without refilling it. One rescuer owns the progress; another starts a new hold.

A completed rescue restores 40 health, preserves ammunition and inventory, and grants 0.75 seconds of protection. A new life generation rejects delayed environmental damage and interaction requests from the previous life. The recovering player rises for 1.1 seconds before moving or firing; protection ends earlier, so nearby enemies remain dangerous. Another lethal hit can down the recovered player again. There are no automatic or manual respawns during a campaign.

An expired casualty becomes a spectator. Q and E cycle active teammates; the chase camera retracts in front of solid cover. Spectators cannot move their body, shoot, revive, heal, operate objectives or collect supplies. All-down teams, including solo players, retain their twenty-second windows; elimination of the last operator ends the mission. New attempts reset the roster and supplies. Disconnects remove markers and boarding requirements. A reconnect from the same running game retains elimination even when the transport assigns a new player ID. The process-session token is not authenticated account identity; restarting the application is not equivalent to reconnecting a proven identity in this LAN architecture.

## Host authority

The existing UDP transport and reliable channel carry this system. Protocol 11 is required on every peer. `XV` snapshots carry ordered per-player health, armor, life generation, body pose, downed timer, rescue owner/progress, healing inventory/progress and elimination. `XM` carries finite medical stock and the host's treatment settings. Only authenticated host endpoints can send these snapshots. Critical changes are reliable; snapshots refresh at 5 Hz. Receivers reject old epochs and out-of-order snapshots, and cosmetic countdown interpolation cannot revive or eliminate anyone.

The host resolves creature, boss and explosive damage, including armor and protection. The existing local movement simulation reports its environmental damage through sequenced, life-bound `MI D` requests; the host makes the final state transition. This is not a new server-simulated movement or anti-cheat system. `MI V` sends short-lived rescue/healing intent and the reconnect token. Clients cannot grant themselves health or decide a rescue outcome. Legacy revive messages and respawn functions cannot change Blackwater life state. Ordinary modes retain their existing revive, damage and respawn paths.

## Medical economy and controls

Four marked medical containers sit in optional locations: the evacuation outbuilding, pumping-station medical locker, quarantine side room, and flight crew stores. Each contains two packs by default, shared by the entire team. Hold E to take a pack; each pack has one owner and stock never regenerates. Carry at most two. Hold H while stationary for 2.5 seconds to restore 35 health, capped at 100. Interruptions preserve the pack; damage or movement cancels progress. Treating or rescuing lowers the weapon and prevents firing. The previous shared instant medicine rewards are removed.

The host reads `assets/extraction/survival.cfg` at the beginning of each attempt:

| Setting | Default | Allowed range |
| --- | ---: | ---: |
| `revive_seconds` | 4 | 2–8 |
| `revive_health` | 40 | 20–60 |
| `revive_protection` | 0.75 | 0–1 |
| `heal_seconds` | 2.5 | 1–5 |
| `heal_amount` | 35 | 15–50 |
| `medical_charges` per container | 2 | 1–4 |
| `carry_limit` | 2 | 1–3 |

Bleed-out permits twenty simulation seconds without active rescue; valid rescue time does not consume that budget. Solo pause suspends simulation; LAN pause does not. Existing recovery to at most 35 health after twelve safe seconds now runs on the host, at 1.5 health per second. Enemy damage, encounter schedules and ammunition budgets remain explicit in the existing campaign definitions. No hidden difficulty compensation or additional weapon upgrades are introduced.

## Presentation and asset review

The existing articulated operator model supplies the collapse, folded knees, torso/head follow-through and two-bone arm IK. A continuous eased fall/recovery blend keeps the body on the captured anchor; an open fall direction and ground samples reduce wall and slope penetration. A rescuer kneels and reaches while turning toward the casualty. The local camera lowers smoothly, the weapon eases down during treatment, and a restrained tint and quiet hurt/breath cadence accompany clear countdown text. Downed operators have red map crosses, a small world marker, name/countdown labels and rescue progress. Elimination, revival and disconnect remove downed markers.

[Mixamo](https://www.mixamo.com/) provides humanoid animations; [Adobe's terms summary](https://helpx.adobe.com/creative-cloud/faq/mixamo-faq.html) permits their use in games and requires an Adobe ID for access. No authenticated asset session or compatible FBX skeletal importer was available here. [Kenney's CC0 Animated Characters 1](https://opengameart.org/content/animated-characters-1) was also checked, but its listed idle/jump/run clips do not supply the required rescue motions. No third-party animation was imported. The shipped animations extend the engine's existing articulated pose system; they are not motion capture or physical ragdolls.

## Validation

The Extraction suites include paused countdown, resumption and late-rescue rules, rescue cancellation and ownership, host/client downings and revivals, simultaneous downings, explosive/boss damage, medical collection races, healing interruption/completion, eliminated hit rejection, spectator transitions, disconnects, reconnect identity and shared defeat. Real UDP tests run a host and two clients in one process and include packet-loss/duplication scenarios. Native OpenGL fixtures inspect the local downed interface and operator collapse/helping poses.

Results are recorded alongside the review build. Separate physical PCs and extended human difficulty/animation playtesting remain outside the available validation. Scripted campaign combat is assisted and does not establish human completion at every difficulty.

Executed on 2026-10-29: native build passed; all 16 regression suites passed (1,326 checks, including 128 Extraction checks); Extraction real UDP integration passed 48 checks; LAN movement/throwable integration passed 57; transport/network extras passed 34 + 37. The local downed HUD and all four operator pose fixtures rendered successfully and were inspected. An earlier zombie soak hit a scheduling spike; the complete idle rerun passed the unchanged 25 ms assertion. The older LAN fixture was updated to tick the new authoritative health owner rather than only changing its mode label.

Timer-pause follow-up (2026-10-29): native rebuild passed; 131 Extraction solo checks and 50 real UDP checks passed. These include a rescue continuing past the original deadline, a paused countdown on both host and client, and cancellation resuming the saved remaining time. The broader regression results above describe the preceding rescue implementation.
