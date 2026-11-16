# Batch 10: Pilgrim, Javelin, Cyclone, Quake and Asterion

Specs 46-50 complete original source geometry for all fifty designs: 150 LODs,
named assemblies, shared materials, documented sockets and reversible authoring
coordinates. This batch is not registered in gameplay. All fifty models pass
83 graphics checks; no performance or gameplay acceptance is implied.

[Five-view sheets](../images/graphics/arsenal/batch10/review/) use the same metre
scale. A [separate detail sheet](../images/graphics/arsenal/batch10/pilgrim-detail/)
shows Pilgrim's curved wooden grip, rounded strap and small front bead. Javelin
uses a long open outer tube, shoulder structure and large carry bridge. Cyclone
has a six-tube capped exterior cluster, broad housing and side feed module.
Quake has a short thick front, lower drum and separate support handle. Asterion
uses layered polygonal emitter rings, a side cell and recessed indicator housings.

Side and three-quarter sheets were opened. Rail supports were added where the
first heavy-weapon profiles showed a gap above their curved receivers. The
launcher cartridge is a separate animated part that must be hidden at idle
when integrated. Asterion's indicator geometry exists; runtime emission and
energy-fire treatment remain pending with its gameplay integration.

## Whole-arsenal comparison

`tools/audit-arsenal-silhouettes.py` compares all 1,225 pairs in side and
three-quarter views at one metre scale. [Ranked results and pair sheet](../images/graphics/arsenal/all-pairs/)
support manual inspection; overlap numbers alone do not establish art acceptance.

The initial comparison exposed Mastiff/Undertow at 0.937 side overlap. Undertow
was revised with a lower receiver, thinner curved stock/pad, slimmer grip and
long smooth oval fore-end. Its grooves follow that curved surface. The revised
pair is 0.789 side / 0.760 three-quarter. The highest remaining side overlap is
Viper/Outrider at 0.834; their barrel length, hammer, upper profile and furniture
remain distinguishable. The closest-pair sheet was opened and reviewed.

The [Undertow revision](../images/graphics/arsenal/batch10/undertow-revision/)
supersedes its earlier batch-05 geometry sheet. Gameplay remains twenty added
weapons / 47 total. Thirty authored models await integration, and the remaining
graphics phases, zombie T44 audit and deferred GPU acceptance are still open.
