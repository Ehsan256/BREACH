# Arsenal production catalog

`arsenal-catalog.json` preserves all 50 source briefs, ten five-weapon batches,
append-only IDs 27-76, required sockets, three LODs and reversible authoring axes.
Run `python tools/prepare-arsenal-catalog.py --check` to check freshness.

The source registry contains 67 weapons: the unchanged original 27, ten new
rifles, eight SMGs, six shotguns, six precision rifles, six LMGs and four pistols.
All 50 original models / 150 LODs are packaged under `assets/weapons/models`.
Forty are registered in source; two pistols, four revolvers and four specialty
weapons remain unregistered. The eighth gameplay batch passes focused checks and awaits
native review and the quiet full suite. The preceding 62-weapon build passes all 51 suites /
5,097 checks, plus 80 networking and 201 standalone zombie checks; its 60 batch
views are reviewed. GPU acceptance remains deferred. Registration and geometry
alone do not satisfy gameplay, visual and performance acceptance.

Storage reserves 96 inventory/XP/upgrade slots and three ownership words.
Profiles migrate each five-weapon roster step while retaining prior ownership
and XP. The current source profile version is 11. Protocol 43 combines upstream
Hunt rotation with the deliberate arsenal storage expansion; a roster-count
handshake additionally rejects incompatible live builds.

The earlier 42-weapon build passes all 51 suites / 4,781 checks plus 80 standalone
networking checks. Later PBR arsenal runtimes have corrupt Desert CSM output, so
their affected benchmark acceptance is withdrawn. Explicit base-level shadow
sampling restores the scene in twelve reviewed four-tier captures; a separate
legacy material table overrun is fixed, with two pixel-identical recovery pairs.
See [recovery evidence](../images/graphics/arsenal/csm-recovery/README.md).
The 47-weapon build passes 50 of 51 suites (4,855 PASS lines); the remaining
failure is the zombie T44 movement audit. All 80 standalone network checks pass.
The revised shotgun poses pass 381 weapon checks; 83 graphics checks cover all
fifty authored models. Fourth-batch native captures are reviewed, with corrected
shotgun reload/optic and Wisp firing cases retained separately. GPU benchmarks
are deferred at the user's request while the main game stays open. The separate
main working directory is untouched.

See `batch-01.md`, `batch-02.md`, `batch-03.md` and the evidence directories under
`../images/graphics/arsenal`. This is not completion of the 50 additions or the
remaining graphics overhaul.
