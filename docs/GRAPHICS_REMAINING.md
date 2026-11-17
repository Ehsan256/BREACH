# Delivery cutoff — 2026-11-17

The user ended further tests and requested delivery within ten minutes. The
current implementation is finalized in this working folder. No further game
tests, captures or GPU benchmarks run after that instruction. The separate main
folder remains untouched.

Delivered:

- All 50 additional playable weapons (77 total), authored models/LODs and
  integrated handling, reloads, progression, Armory and networking.
- Saved Fullscreen/Windowed choice, F11/Alt+Enter and window restoration.
- Very Low materials, smaller textures, cheaper terrain/water and basic foliage.
- The implemented Desert PBR/terrain/foliage/water/lighting/shadow work, opt-in
  screen AO, authored pine/dead/broadleaf assets and renderer fixes.
- Latest main through `2504a7d`, including its modes and weapon improvements;
  combined network protocol 45.

The full graphics-overhaul plan remains incomplete. Outstanding work includes:

- Material and vegetation rollout/audit across the other maps, including tree
  placement, trunk collision and far impostors.
- Remaining species, building/prop detail, decals and environment dressing.
- Character materials, LODs/batching and remaining combat-effects improvements.
- Remaining fog/grading/lighting rollout and advanced post-effect evaluation.
- Unfinished native visual review and final all-map/continuous-motion acceptance.
- Deferred GPU benchmarks, low-end performance tuning and final performance
  acceptance for the expanded arsenal and graphics.

Existing passing checks and retained failures are documented in
[main integration](MAIN_GRAPHICS_INTEGRATION.md) and
[display/Very Low](DISPLAY_GRAPHICS_OPTIONS.md). They were run before the cutoff;
the delivered engine's last change is the air-support test-fixture correction.
No claim is made that every graphics-plan item is complete or performance-approved.
