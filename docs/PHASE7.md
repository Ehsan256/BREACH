# Phase 7 — photo / editor / perf / dormant cleanup (#13–#16)

Stacked initially on Phase 5 (`muse/finish-deferred`, proto 104) in
parallel with Phase 6. **NET_PROTO 106** (105 is reserved for Phase 6
BLACK BOX/CONVOY; after Phase 6 lands this branch retargets/rebases onto
`muse/blackbox-convoy-draft` and stays at 106, above Phase 6's 105):
PV snapshot `P7` extension (live emotes + arena layout revision/hash),
`MI EM` emote requests, reliable `LAY` layout share, four host toggles
on `HC1`. All players need the same build. Actions/CI untouched
(disabled; verification is local build/playtest).

Every feature has a host toggle, **default ON**, synced on `HC1`,
persisted in `breach.cfg`, shown in the lobby/match-settings rows
generated from the host-config registry: `photo_mode`, `emotes`,
`map_editor`, `enemy_batching`. Pure rules live in `src/phase7.h/.cpp`
(no `game.h` dependency, Linux-harness tested); Game glue in
`src/phase7_game.cpp` and the choke points named below. Tests:
`--phase7test` / `--alltests` suite `phase7` (95 suites). New rebindable
actions: photo `[`, emote wheel hold `U`, editor `]`
(`key_photo`/`key_emote`/`key_editor` in `breach.cfg`; old configs get
the defaults via the settings migration).

## #13 Photo mode + emote/taunt wheel

**Photo mode** (`[`): detached free camera (WASD + Space/C rise/sink,
Shift fast, mouse look), HUD hidden except a one-line hint, body stays
where it stood and cannot fire. **Freeze** (`F`) stops the whole local
simulation offline; on a LAN host the match keeps ticking for everyone
else (your body input is frozen), and clients can never freeze the host.
Camera is clamped to a 140 m radius / 90 m ceiling volume. Toggle OFF
refuses entry for everyone.

**Emote wheel** (hold `U`, steer with the mouse, release): WAVE, SALUTE,
TAUNT, DANCE, POINT, CLAP, BOW, FLEX. Clients request with
`MI EM epoch life emote`; the host validates alive/sealed state and owns
the anti-spam cooldown (2.5 s, 5 s for the same emote again), then the
pose replicates in the PV `P7` extension so everyone sees the bobbing
lean marker + raised-arm pillar and hears the pitched blip at the body.
Sealed while seated (Derby/Death Race), disguised (Hunt/Prop Panic) or
dead, so an emote can never leak a disguise. **Deferred:** full skeletal
emote animation (presentation is a marker/pose accent, no hitbox change)
and emote bots.

## #14 Map editor lite

Host/offline only, in Skyfall and Demolition Derby (`]`): place crates
(`1`) and ramps (`2`) on a 1 m grid at the aim point, `B` place, `N`
remove top piece, `R` rotate ramp, `T` stack level (crates to level 2),
`F5` save / `F6` load `layouts/skyfall.layout` / `layouts/derby.layout`
(one-line `BL1` text format). Validation is shared pure code, host and
client alike: max 64 pieces / 24 ramps, inside the arena (12.5 m Skyfall
/ 34 m Derby), centre spawn clearance, no overlap, stacked crates need
support, ramps sit on the floor. Every edit commits immediately:
colliders/ramps rebuild locally and the host shares the layout on LAN
with the reliable `LAY epoch rev BL1...` line (re-sent every 5 s and on
peer-count change so late joiners converge; the PV `P7` extension
carries rev/hash so a client knows when it is stale). Clients cannot
edit. **Deferred:** editing outside a live arena match (lobby editor),
named layout slots, Derby car-vs-crate tuning beyond the shared collider
set (playtest item).

## #15 Deep perf + asset compression tooling

**Enemy draw-call merge:** the soldier pass collects every part, groups
identical (mesh, material slot, surface texture, surface kind, heat,
quantized base colour) draws and issues one instanced draw per group
(instance matrix at attribute locations 8–11 in `SCENE_VS`, gated by
`uInstanced`; fragment shaders unchanged, so the external/PBR/legacy
fragment paths all stay correct). Held weapons, muzzle flash, creature
and signature meshes stay individual fallback draws. Far LOD adds a
28 m cut for helm/boot/accent on top of the existing 45 m
glove/metal/gear cut. Before/after counts are computed every frame
(`gfxperf::enemyDrawsBefore/After`, shown as `ENEMY before->after` on
the F3 graph): the pure model in the tests is 14 soldiers × 22 parts +
14 fallback = **322 → 36 draws**. Toggle `enemy_batching` OFF restores
the per-part path. **Deferred:** shadow-pass and face-pass instancing,
net-player body instancing, and any FPS claim — measure with `--bench`
on the dev PC (see docs/PERF.md).

**Asset compression:** `tools/compress-assets.py` — `audit` (read-only
size report; the repo's own `assets/` are procedural/JSON, so it
honestly reports 0 texture/audio files there), `textures` (PNG via
oxipng/pngquant, TGA/BMP→PNG via Pillow) and `audio` (WAV→OGG Vorbis
q5 via ffmpeg). Dry-run by default; `--apply` writes to
`build/compressed-assets/` (or `--out DIR`) and never rewrites assets
in place. No bulk asset rewrite in this PR, by design.

## #16 Dormant S&D / Castel / Train deletion

The three removed modes keep their enum values (3/8/10), names, wire
fields (PV `castleCarrier`, PM bomb fields, QS/QR shapes) and save bits
forever; their simulations are deleted:

- **S&D:** bomb plant/defuse tick, round start/end and on-kill bomb
  handling removed from `modes.cpp`; HUD/minimap/world/event
  presentation removed from `modes_glue.cpp`. KC/HP/streaks unchanged.
- **Castel:** flag tick/release and flag rendering stubbed
  (`castel_mode.cpp`, `castel_render.cpp`); `castelOn()` always false,
  carriers pinned to −1.
- **Train:** brake/route simulation and mode glue/HUD stubbed
  (`train_mode.cpp`, `train_game.cpp`, `train_render.cpp` HUD);
  `trainOn()` always false, QS/QR refused. The Train **map**, passing
  scenery and its collision stay playable in surviving modes, as does
  Wooden Palace.
- **Saves migrate:** selected removed mode → TDM (menu, net, CLI
  `--pvp-mode`), Quick Play bits cleared, recents/favourites dropped
  (existing Phase 1 gates, now covered by tombstone suites).
- Suites `castel`, `train-mode-test`, `train-game` rewritten as
  tombstone tests; `--castel-nettest`/`--train-nettest` likewise.
  `train-map-test` (the map) is unchanged.

Snapshot pushes cannot delete files, so deleted simulations live on as
small tombstone stub files with the same symbols; a future real-git
cleanup can remove the files themselves.

## Playtest checklist

1. Local build (`build.ps1`), `--phase7test`, `--alltests`,
   `bash tools/trust-gates.sh`.
2. Photo `[` offline: freeze, fly, HUD hidden, `F` unfreeze, `[` exit
   back in your body; LAN client photo (match runs on, no freeze);
   toggle OFF refuses.
3. Emotes: hold `U`, each sector; LAN client emote seen/heard by host
   and others; spam is cooldown-gated; sealed in Derby/Prop; toggle OFF.
4. Editor: Skyfall crates stack + ramp walkable, ring-outs still work;
   Derby layout shared to a LAN client (join late, layout arrives);
   caps/overlap/centre rejections; save, restart, load; client `]`
   refused; toggle OFF.
5. Perf: F3 graph `ENEMY before->after` in a bot match; `--bench`
   before/after with `enemy_batching` on/off; look for colour/texture
   mix-ups on operators, zombies, hit-flash, corpses; far LOD pop-in.
6. Dormant: old config with S&D/Castel/Train selected or ticked loads
   as TDM/cleared; Train and Wooden Palace maps still play in TDM;
   KC/HP/streaks unchanged.
7. Fresh config: all four toggles ON, sync to clients, persist; new key
   bindings appear in settings and rebind cleanly.
