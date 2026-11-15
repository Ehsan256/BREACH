# Evolution arsenal validation — 2026-11-15

Six original 3D firearms extend the shared race to twenty stages. Existing weapon IDs stay unchanged; the new IDs are 21–26. The M4 starts the race, the eighteen middle weapons are shuffled, and the Katana remains the winning weapon. See [mode rules and weapon roles](evolution-mode.md).

The new meshes include their own receivers, furniture, sights, magazines and moving assemblies. First-person and remote operators share the geometry. Reloads include a rear-loading bullpup, individual lever-rifle cartridges, hinged double barrels and a revolver cylinder/speedloader. Existing cached material maps and sound banks are reused. No external model or image download is required.

## Build and checks

The Windows build completed with `build.ps1 -Out build_evolution_review -MaxJobs 3`.

| Check | Actual result |
|---|---|
| Evolution rules and gameplay | 118 passed, zero failed |
| Complete Evolution match over real loopback UDP | 139 passed, zero failed; repeated with a different shuffled race |
| Ordinary PvP UDP, including all 27 weapon presentation IDs | 76 passed, zero failed |
| Hands, sights and mechanical animations | 201 passed, zero failed |
| Weapon/reload suite | 296 passed, zero failed |
| Saved-run checkpoints | 38 passed, zero failed |
| Final focused PvP suite after correcting the protocol assertion | 463 passed, zero failed |
| Final network protocol suite | 73 passed, zero failed |

The Evolution network fixture earns all twenty stages through actual attacks, includes armed launcher projectiles and the final Katana kill, and checks host/client agreement, a joining observer, rematches, finalist disconnects, three-shot bursts, close-range pellet damage and bot launcher ownership. Respawns use the real Space input after the two-second delay. It also checks that a duplicated bot impact cannot advance the race twice.

Damage tests exercise the host health path and actual grenade detonation: all three shotguns receive 5x damage through six metres, tapering smoothly to normal at twelve metres; M320 player blast damage receives 3x once. Cover, original blast radius, unarmed duds, normal-mode balance and weapon eligibility remain checked. Burst tests cover tap/hold cadence, empty magazines, reload/switch/focus/death cancellation and the final round's bolt animation.

Twenty-six native 1280x720 captures cover every new gun at rest, aimed and at two reload fractions, plus firing captures of the Frontier and Trident. The fixture checks the weapon ID at the saved frame, and firing captures require actual shots (three Frontier shots and twelve Trident shots). Visual review led to corrected stock grips, clear sleeves around the sights and reload angles that expose the loading action. Actual skinned sleeve geometry now has aiming-clearance regression checks.

The complete suite and captures used engine SHA256 `ECE1A36FE4784D94BAEE5B6F74C8A3AEB5C831F43590C28FF8C604C595293315`. The delivery rebuild, SHA256 `728E2882062D3D263905B45ECFDF4CC8DE5D325E16450F188911340A8926C67D`, changes only two test assertions to expect protocol 36. Production gameplay, rendering and assets are identical between these binaries.

## Remaining limitations

The full `--alltests` invocation returned nonzero: **44 of 46 suites passed**, with 4,307 logged passing checks. One failure was the stale protocol-35 assertion, subsequently corrected and verified by the focused PvP run. The other suite was Zombie T46: worst updates of 34.006 ms and 54.058 ms exceeded its 25 ms CPU budget. Corpses stayed bounded and no frozen enemies were detected. This timing failure was also present in the [previous performance validation](pvp-frame-pacing.md).

The separate Hunt UDP fixture passed 44 checks and failed two movement/correction checks. Both failed on the previous review build as well: that baseline passed 41 and failed five. Its verified baseline DLL SHA256 is `464BB461EFC5B50539B9375C3B3E33D75CF79D166F6DDE73BC3484412D7EAEFC`. These unrelated failures remain unresolved; the full multiplayer suite is not claimed to pass.

Networking was exercised through real UDP sockets on one Windows PC. Separate physical LAN computers, WAN conditions and a human multiplayer session were unavailable. Native GUI captures ran on an inactive private desktop. Captures use a fixed simulation step and are not frame-rate benchmarks. All LAN participants need matching protocol-36 builds.

## Reproduce

```powershell
.\build.ps1 -Out build_evolution_review -MaxJobs 3
.\tools\run-headless-tests.ps1 -Build build_evolution_review -Label review -Suites @('evolution-test','evolution-nettest','hands-test','reloadtest','pvptest','nettest','alltests')
.\tools\capture-weapons.ps1 -Build build_evolution_review -Only 'w24-idle,w24-ads,w24-reload,w24-reload-late,w24-fire,w25-reload-late,w26-reload-late'
```

Local logs, binary hashes and capture manifests remain in `build_evolution_review/`. Ordinary player settings and executable files in `build/` were left intact.
