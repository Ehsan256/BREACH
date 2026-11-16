# Arsenal batch 02: integration and validation

**Open regression:** later Desert scene captures are corrupt with CSM enabled
in these PBR arsenal candidates. The earlier frozen CSM/legacy-rifle runtime
and the newer single-shadow control render correctly. Desert timing rows are
retained as diagnostic data, not performance acceptance. No affected runtime
has been promoted. A separate fallback prewarming crash was traced to a
five-entry material table and corrected with shared finish definitions;
forced-shader-failure and explicit-legacy poses are now pixel-identical.


Append-only IDs 32-36 are AR-06 Redwood, AR-07 Nomad, AR-08 Halcyon,
AR-09 Cinder and AR-10 Aegis. Redwood has wood furniture and iron sights;
Nomad a long shroud and hinged open stock; Halcyon a long barrel, adjustable
stock and tubular magnified optic; Cinder a short cage handguard and triangle
stock; Aegis a faceted receiver and spine stock. All are original CC0 geometry.

The main merge at `0e974a1` includes Hunt rotation and the Pool launcher. The
combined 37-weapon build passes 51 suites / 4,713 checks plus 80 networking
checks. Gameplay tests cover magazine conservation, firing, handling, icons,
three-word ownership, profile migration and network roster rejection.
Redwood rejects foregrips; Nomad keeps its fixed magazine customization.
Extraction retains its original campaign ammunition roster.

The [native evidence](../images/graphics/arsenal/batch02/) includes 25 first-person
poses, 15 three-operator world poses and 20 live-GL preview/cosmetic poses.
The pose sheets show framed models, different early/late reload states,
usable sights and attached major assemblies. Native logs independently verify
held weapon, frozen reload phase, world orientation and GL state restoration.
Fine distant LOD transitions remain a separate validation requirement.

The initial 20-row sweep is retained: Desert Medium was 57 FPS / 17.41 ms wall /
12.74 ms GPU, so this result did not pass acceptance. A matched seven-player
world fixture measures existing/new world weapons at 11.32/11.35 ms GPU,
420/426 draws and 707K/642K triangles. The fixture replaces the normal enemy
population; it is not an additional seven actors on top of that population.

The later scalar uniform cache has four exact-pixel comparisons and a full
Medium sweep at 79/76/63/64/63 FPS. These newer results use the same 37-weapon
roster but also include actual named optic glass. See batch 03 evidence for
engine hashes and the remaining full-suite zombie audit issue. Percentile
smoothness and High-tier headroom remain open; the primary build has not been
promoted to this checkpoint.
