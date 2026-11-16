# Arsenal production catalog

`arsenal-catalog.json` preserves all 50 source briefs, ten five-weapon batches,
planned append-only IDs 27–76, required sockets, LOD requirements and a
right-handed authoring-to-engine rotation. `prepare-arsenal-catalog.py --check`
checks freshness against the specification and the existing 27-name ID boundary.

Five entries are now `implemented_pending_acceptance`, with 15 authored LODs
and measured socket transforms. The remaining 45 remain `planned_not_registered`.
Empty authored model and socket-transform fields do not count as completed assets
or playable guns. The working registry has 32 weapons. AR-03 Bastion, AR-04 Kestrel
and LMG-01 Atlas collide with existing names; class codes qualify all new names.

The first playable batch must connect five distinct models to weapon definitions,
presentation/handling, inventory/UI, first-/third-person rendering and networking,
then pass geometry/silhouette, gameplay, save/load and replication checks.
The source now reserves 96 inventory/XP/upgrade entries and three ownership words;
that expansion is under validation with protocol 42. Reserving a future ID in
this catalog does not register a model or gameplay definition. See `batch-01.md`
for the current acceptance limits and `../graphics-architecture.md` for migration.
