# Movement and hands: first implementation pass

2026-11-17, `graphics-overhaul`, `D:\Game\BREACH`.

This is the first bounded implementation of
[the plan](MOVEMENT_PHYSICS_HANDS_PLAN.md), not completion of all its phases or
a verified match to the inaccessible artifact. No gameplay tests, screenshots
or benchmarks were run, in accordance with the user's instruction.

Changes:

- Normal movement integrates acceleration, friction and collision in bounded
  120 Hz substeps, up to twelve per frame. Jump/traversal input remains once per
  frame; RPG launch flight retains its existing separate solver.
- Ground acceleration/braking respond faster. Acceleration now uses the selected
  movement speed, including its modifiers, so sprint is not driven by walking
  speed. Configured top speeds, jump impulse, gravity and collider dimensions
  are retained. Reaching those configured speeds changes actual movement.
- Crouch and landing springs consume the full frame duration with exact damped
  integration instead of discarding time above 33 ms. Viewmodel response follows
  the game's elapsed time up to its existing 100 ms frame bound.
- The connected gun/hand root follows turn velocity with spring smoothing;
  ADS reduces cosmetic sway. Existing weapon sockets, fixed hand scale, fingers,
  reload contacts and shared arm solver remain in use across all 77 profiles.
- Weapon mass adjusts movement inertia. The Camera Effects slider also controls
  cosmetic idle, bob, sprint swing, turn sway and landing motion. Recoil, wall
  avoidance, weapon operations and reload timing remain functional.
- FOV/breath and locomotion smoothing use time-based response. No network packet,
  profile format, movement input or Evolution rotation change is introduced.

The implementation touches three existing source files and adds no assets or
global header dependencies. It compiles and is installed in `build/Breach.exe`.
Settings are preserved; main and the separate main working folder are untouched.

`MW4_LEGACY_MOTION=1` selects the previous controller tuning and motion response
for comparison or rollback without changing a saved player profile.

Runtime feel, collision behavior under varying frame rates and performance are
unverified. Reference-specific tuning, additional hand/action authoring and the
material/texture pass remain open. Earlier test reports do not validate this pass.
