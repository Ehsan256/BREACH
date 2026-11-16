# Batch 07: Atlas, Goliath, Drumline, Forge and Tempest

Specs 31-35 have original named assemblies, three LODs and documented sockets.
They are registered as candidate gameplay IDs 57-61. Build, focused checks and
native visual review are complete. The quiet full suite passes; GPU acceptance remains
pending. Native geometry passes; the
[five-view sheets](../images/graphics/arsenal/batch07/review/) use actual exported
triangles at one shared metre scale.

Atlas has a long conventional receiver, lower box and front carry arch.
Goliath uses an upper-side feed box, raised optic and folded supports. Drumline
has a circular lower drum and a short solid stock. Forge has a dense polygonal
front, stepped box and carry structure integrated nearer the receiver. Tempest
has the longest narrow front and an open folding stock.

The first Forge outline was too close to Atlas. Its open front was replaced
by an armored shroud and its handle moved rearward; the revised side sheet was
opened and reviewed. LODs preserve these primary differences. Gameplay feed handling and FP/world/preview rendering have since been implemented and reviewed; GPU acceptance remains open.

## Gameplay candidate

| ID | Weapon | Feed | Capacity | RPM | Reload base |
|---|---|---|---:|---:|---:|
| 57 | LMG-01 Atlas | Lower box | 90 | 680 | 5.4 s |
| 58 | Goliath | Top-side box | 120 | 560 | 6.5 s |
| 59 | Drumline | Lower drum | 75 | 820 | 4.8 s |
| 60 | Forge | Lower stepped box | 100 | 650 | 5.8 s |
| 61 | Tempest | Lower compact box | 60 | 760 | 4.0 s |

All five use automatic fire, a shared support-weapon reload event profile and
their own authored contacts. Goliath's box lifts upward and seats from above;
the lower containers withdraw downward. Drumline's glove holds the drum hub.
Atlas, Forge and Tempest accept foregrips; Atlas, Goliath and Drumline retain
fixed container capacity and cosmetic customization. Profile version 10
migrates the prior 57-weapon roster. The full functional suite passes; performance acceptance remains deferred.

## Native evidence

The [capture set](../images/graphics/arsenal/batch07/) records 25 first-person,
15 world and 20 Gunsmith views with logs and hashes. All three sheets were
opened and reviewed. Goliath's upper box clears the receiver during insertion;
Drumline retains its round lower feed, and Forge/Tempest preserve their different
front and stock outlines through customization.

The candidate passes 468 weapon, 411 hand/anatomy, 179 Armory, 91 profile and
83 graphics checks. New geometric ray checks verify all five actual magazine
grasp contacts against their modeled outer surfaces, in addition to upward or
downward withdrawal. Precision and support rifles now have class-specific aim
settling and sprint-to-fire delays; original weapon timings are unchanged.
The quiet full run passes all 51 suites / 5,097 checks, 80 networking checks and
201 standalone zombie checks. Logs and manifests are in [validation](../images/graphics/arsenal/batch07/validation/). GPU benchmarks remain deferred by the user.
