# Batch 05: Riptide, Ironclad, Undertow, Thunderhead and Longview

Specs 21-25 have original source models, three LODs, named assemblies, reversible
authoring coordinates and documented sockets. They are registered as candidate
gameplay IDs 47-51. The native capture set is complete; final batch acceptance
and GPU measurements remain open.
The [five-view sheets](../images/graphics/arsenal/batch05/geometry/) retain actual
triangles at one shared metre scale; source hashes and LOD overlap are recorded.

Riptide has a rear-heavy bullpup body and vertical front grip. Ironclad uses a
large detachable box and an open stock. Undertow has a long low twin-tube line
and smooth pump. Thunderhead has the broadest reinforced shotgun receiver.
Longview's long slender barrel, tubular scope and adjustable-looking traditional
stock distinguish the precision-rifle transition.

The geometry suite passes. Tube-fed shotgun `Magazine` parts are individual
animated shells, not floating detachable tubes; the fixed tubes are in Handguard.
They must be hidden at idle when gameplay is integrated. Gameplay, materials in
engine, reload/aim/world poses and performance acceptance remain open.

## Gameplay integration candidate

| ID | Weapon | Feed / action | Capacity | RPM | Stock sight |
|---|---|---|---:|---:|---|
| 47 | Riptide | Individual shells / semi-automatic | 8 | 210 | Red dot |
| 48 | Ironclad | Detachable box / semi-automatic | 8 | 180 | Red dot |
| 49 | Undertow | Individual shells / pump | 7 | 95 | Iron |
| 50 | Thunderhead | Individual shells / pump | 5 | 70 | Red dot |
| 51 | Longview | Short detachable box / manual bolt | 5 | 48 | Scope |

Riptide's support hand uses its built-in vertical grip and moves to the rear
loading port for each shell. Its empty reload charges the action without moving
the fore-end. Ironclad exchanges its box. Undertow and Thunderhead rack their
authored fore-ends and eject during the pump stroke. Longview opens the bolt with
the firing hand, exchanges the short recessed magazine with the support hand,
then closes the bolt. Its spent case ejects during the manual cycle.

Source profile version 8 migrates the prior 47-slot roster while retaining old
ownership and granting the five new IDs. The existing protocol 43 roster guard
rejects clients with a different registered count. The separate main folder and
primary playable checkpoint have not been changed. GPU benchmarks remain
deferred at the user's request.

## Native evidence and checks

[Captured views](../images/graphics/arsenal/batch05/) include 25 first-person,
15 world and 20 Gunsmith images, with logs and hashes from one frozen runtime.
Three additional Riptide reload images record a subsequent turn of the rear
housing. Its bulky butt still limits loading-port visibility; further pose
polish remains open. Separate source hashes identify both binaries.

The later `port2/` views, produced alongside batch 06, turn the rear side fully
toward the camera and move the gun across the chest. They improve receiver
visibility; the loading hand still needs its pouch contact moved to the visible
side. The earlier candidates remain diagnostic evidence.

The final `port3/` views, captured with batch 07, move the pouch contact to that
visible side. Both arms, the receiving glove and the held shell are now visible
in the reviewed full-resolution reload image. These two FP images and the new
world reload supersede the earlier Riptide pose candidates. The corresponding
62-weapon candidate passes the focused weapon and anatomy checks; its quiet full
run and GPU acceptance remain pending.

The corrected support contacts use the rear portion of Undertow's long pump
and Longview's broad fore-end, without changing anatomy, sight alignment or
reach limits. The candidate passes 411 weapon checks, 351 hand checks,
177 Armory checks and 83 graphics checks. A 4,933-check full run and 80 network
checks pass before the later screamer correction. Its standalone zombie soak
then exposes range-holder false positives; the failure is retained.

Screamer selection hashes enemy IDs as well as using the encounter's random
stream. The horde fixture now isolates both inputs and covers three ID cohorts
across five maps. The watchdog and audit recognize screamers holding their
intentional 11-20 metre band; normal chasers and screamers outside that band
still require progress. Dedicated live-behavior checks verify both cases.
The expanded run finds no frozen chasers, but retains a 26.849 ms CPU outlier
above its unchanged 25 ms limit while captures were active. The quiet full run passes all 51 suites / 4,946 checks, followed by 80
network checks and 201 standalone zombie checks. Earlier near-melee jam evidence remains archived; a passing run
does not erase that historical failure.
