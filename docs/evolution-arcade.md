# Evolution arcade additions

Evolution keeps the shared shuffled weapon ladder, existing damage rules, three recon drones per life, and the match-winning Katana kill.

## Promotion Rush

A credited kill refreshes a two-second, 20% movement boost. It never stacks, increases damage, survives death, or returns on respawn. The new weapon draws in 0.26 seconds. A cyan countdown and subtle edge streaks communicate the active boost. Local players and bots use the same authoritative match event.

## Decoy

Each life also receives one **DECOY**, selectable beside the three drones using the existing gadget switch binding. Hold/release the gadget key to lift and deploy its projector. The default bindings are shown in the live equipment HUD and respect remapping.

The copy uses an animated operator model and the owner's weapon, runs for up to six seconds, follows collision-valid ground, and makes spatial footsteps. It dissolves on expiry and visibly shatters when shot. It has no health, never joins the player roster, cannot grant a kill or weapon advancement, and does not stop the bullet from hitting something behind it. A blocked deployment preserves the charge; promotion and reconnect do not replenish spent stock. Bot opponents can be distracted by visible copies.

## Optional Arena Chaos

**ARENA CHAOS** is OFF by default in Evolution's match setup. The host or offline player can enable it before deployment; clients inherit the host's setting. The setting is locked during a match and retained for rematches.

Events have a four-second warning and a fourteen-second active period, with quiet gaps between them:

- **Low Gravity:** lighter gravity with ordinary jumping controls and existing ceiling/floor collision.
- **Launch Pads:** temporary visible pads on validated floor surfaces launch grounded players; individual cooldowns prevent repeated triggering. Maps without a valid launch location substitute Overclock.
- **Overclock:** 25% faster reload handling. Combined with comeback assistance, total reload speed is capped at 1.5 times normal.

Events do not increase damage, skip weapon stages, change permanent weapon definitions, or affect other modes. The host owns the event clock and choice. Destructible-floor validation prevents pads from launching players from missing floors.

## Personal rivalries

Each pair of opponents has its own head-to-head score. Three unanswered kills against the same rival trigger **DOMINATION**; killing a rival who has dominated you triggers **REVENGE**. Other opponents' kills do not erase that personal contest. Animated cards use distinct colors, moving accents, sound, and the rival's name. These are presentation awards, without extra damage or progression.

The result screen also records the largest recovered stage deficit, most deaths endured on one weapon, and shortest Katana life before death. An award with no qualifying event says so instead of inventing a winner. Rivalries and awards reset on a new match.

## Recorded final kill

The host continuously retains a bounded rolling recording of actual player and bot transforms, lives, weapon presentation, and animation channels. A validated winning Katana kill selects the killer and victim from this history. The replay shows their recorded approach, slow-motion impact, weapon animation, cinematic camera, names, and audio before the existing result/rematch screen.

Replay packets use the existing reliable PvP transport, with bounded chunks and epoch/event validation. Playback never rewinds live health, ammunition, scores, or rewards. Space, Enter, or Escape skips locally. Missing or incomplete footage falls back to the result screen rather than fabricating an attack. Replay cameras test world cover; dynamic map objects continue rendering.

Network protocol 39 is required on all participating builds.

## Repeatable validation

Build an isolated output directory with `build.ps1 -Out build_evolution_arcade_review -MaxJobs 3`.

Run individual native suites on an inactive desktop:

```powershell
.\tools\run-headless-tests.ps1 -Build build_evolution_arcade_review -Label arcade -Suites @(
  'evolutionarcadetest', 'evolutionarcadenettest',
  'evolutiondecoytest', 'evolutiondecoynettest',
  'evolutionchaostest', 'evolutionchaosnettest',
  'evolutionreplaytest'
)
```

The network suites use real localhost UDP peers. This validates transport and game-state paths; it is not a substitute for a test across separate physical computers.

Capture actual native rendering on an inactive desktop:

```powershell
.\tools\capture-evolution.ps1 -Build build_evolution_arcade_review -Only @(
  'rush', 'domination', 'revenge', 'awards',
  'decoy-held', 'decoy-launch', 'decoy-run', 'decoy-shatter',
  'chaos-warning', 'chaos-gravity', 'chaos-pads', 'chaos-overclock', 'replay'
)
```

Each capture writes a screenshot, fixture validation log, and binary hash. Scripted capture fixtures arrange scenarios for visual inspection; separate gameplay tests exercise the runtime behavior. Screenshot frame timing is not a performance benchmark.
