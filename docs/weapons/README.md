# Arsenal production catalog

`arsenal-catalog.json` preserves all 50 source briefs, ten five-weapon batches,
planned append-only IDs 27–76, required sockets, LOD requirements and a
right-handed authoring-to-engine rotation. `prepare-arsenal-catalog.py --check`
checks freshness against the specification and the existing 27-name ID boundary.

All entries explicitly remain `planned_not_registered`. Empty authored model
and socket-transform fields do not count as completed assets or playable guns.
The live game still has its original 27 weapons. AR-03 Bastion, AR-04 Kestrel
and LMG-01 Atlas collide with existing names; class codes qualify all new names.

The first playable batch must connect five distinct models to weapon definitions,
presentation/handling, inventory/UI, first-/third-person rendering and networking,
then pass geometry/silhouette, gameplay, save/load and replication checks.
Before expanding beyond the current 32-entry capacities, profile/Armory/upgrade
arrays and 32-bit weapon masks need an explicit migration. Reserving a future ID
in this catalog does not expand those runtime capacities or change protocol 36.
