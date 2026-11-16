# Arsenal production catalog

`arsenal-catalog.json` preserves all 50 source briefs, ten five-weapon batches,
append-only IDs 27-76, required sockets, three LODs and reversible authoring axes.
Run `python tools/prepare-arsenal-catalog.py --check` to check freshness.

The source registry contains 77 weapons: the unchanged original 27 plus all 50
new designs (ten rifles, eight SMGs, six shotguns, six precision rifles, six LMGs,
six pistols, four revolvers and four specialty weapons). All models / 150 LODs
are authored, packaged and integrated. The complete 77-weapon build passes all
51 suites / 5,349 checks, 80 standalone networking and 201 standalone zombie
checks. The final batch also passes focused handling, Armory,
profile and LAN checks, with 60 native views and four fallback controls reviewed.

The preceding 72-weapon build passes all 51 suites / 5,265 checks, plus 80
networking and 201 standalone zombie checks. GPU acceptance remains deferred.
The broader graphics overhaul remains in progress, and the primary runtime has
not been promoted. See [batch 10](batch-10.md) for the current evidence and limits.

Storage reserves 96 inventory/XP/upgrade slots and three ownership words.
Profiles migrate each five-weapon roster step while retaining prior ownership
and XP. The current source profile version is 13. Protocol 44 adds authenticated launcher identity to the expanded arsenal
transport; a roster-count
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
`../images/graphics/arsenal`. Gameplay integration of all 50 additions is complete;
deferred performance acceptance and the remaining graphics overhaul stay open.
