# Screen ambient occlusion checkpoint

This opt-in candidate adds depth-derived AO to ambient and IBL shading. LOW
retains baked AO. MEDIUM uses six half-resolution samples, HIGH twelve at half
resolution, and ULTRA sixteen at full resolution. A depth-aware filter rejects
silhouette leakage. Direct sunlight and local-light BRDF terms are unchanged.
`MW4_SSAO=1` requests the effect; `MW4_NOSSAO=1` wins. Defaults remain disabled
while GPU benchmarks are deferred at the user's request.

All 66 native records are reviewed. The [comparison sheet](ao-comparison.png)
covers four Desert poses at four presets. Twelve raw AO readbacks are finite,
bounded and non-white. LOW's four pairs are pixel-identical. Three original
pre-AO reference pairs are exact. The original Medium oasis disabled capture
differs in 21 pixels within a 5x5 patch (maximum channel difference 72/255,
mean absolute channel difference 0.000051/255). A separate pre-AO repeat and
post-network-fix disabled control both match the original pre-AO view exactly.
The original difference is retained without claiming exact parity for that
capture. Two forced initialization failures match the disabled path exactly.
Odd 1281x721 views remain centered without a
dark border. The independent Armory preview pair is pixel-identical.

Eight-frame [MEDIUM](sheets-motion-medium/) and [ULTRA](sheets-motion-ultra/)
sequences retain readable contacts during camera motion. [First-person views](weapons/)
show Asterion idle and reloading. Review corrected viewport sampling, background
AO projected onto foreground foliage, and loss of independently baked contacts.
Instanced objects and actors remain outside this candidate's depth occluders;
their baked shading is retained. These checks cover the Desert slice and the
weapon fixtures, rather than every map and weather state.

The initial full regression failed two reconnect assertions. Separate accepted
77-weapon and candidate PvP runs both passed, but a new deterministic test
reproduced an authenticated late HELLO reserving a healthy player again. The
transport fix preserves a healthy same-endpoint connection and avoids counting
another join. Its focused gate passes 464 PvP and 80 network checks. The original
failure, deterministic reproducer and passing focused runs remain in
[validation](validation/). The post-fix gate passes all 51 suites / 5,356 checks,
80 standalone networking checks and 201 standalone zombie checks.

Native captures use the original AO binary; only `net.cpp` and
`reconnect_test.cpp` change in the post-fix binary. Source comparison and both
runtime/PE receipts are retained. Two post-fix native fort views match their
original enabled references exactly. The original native DLL is also preserved in
the private review folder. No rendering source changed between these binaries.

Depth and AO now have separate GPU timer passes. Historical `world` included
depth, so comparisons use `world + depth` across both log layouts. Parser
compatibility was checked against existing logs; no new GPU benchmark was run.
The two RG16F targets require eight bytes per allocated AO pixel combined,
excluding driver overhead. No measured performance, VRAM or preset acceptance
is claimed. The primary playable runtime and separate main folder are untouched.
