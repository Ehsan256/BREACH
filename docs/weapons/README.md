# Arsenal production catalog

`arsenal-catalog.json` preserves all 50 source briefs, ten five-weapon batches,
append-only IDs 27-76, required sockets, three LODs and reversible authoring axes.
Run `python tools/prepare-arsenal-catalog.py --check` to check freshness.

The source registry contains 42 weapons: the unchanged original 27, ten new
rifles and five new SMGs. Fifteen original models / 45 LODs are packaged under
`assets/weapons/models`. Their status is `implemented_pending_acceptance`;
registration and geometry alone do not satisfy gameplay, visual and performance
acceptance. Thirty-five designs remain unimplemented.

Storage reserves 96 inventory/XP/upgrade slots and three ownership words.
Profiles migrate each five-weapon roster step while retaining prior ownership
and XP. The current source profile version is 6. Protocol 43 combines upstream
Hunt rotation with the deliberate arsenal storage expansion; a roster-count
handshake additionally rejects incompatible live builds.

The 42-weapon build passes all 51 suites / 4,781 checks plus 80 standalone
networking checks. Native SMG captures and fresh performance acceptance are
in progress. The 37-weapon predecessor's initial sweep failed Desert at 57 FPS;
its later cache build reaches 63-79 FPS. An intervening full-run zombie movement
failure and a successful standalone rerun are retained alongside the new full pass.
The separate main working directory is untouched.

See `batch-01.md`, `batch-02.md`, `batch-03.md` and the evidence directories under
`../images/graphics/arsenal`. This is not completion of the 50 additions or the
remaining graphics overhaul.
