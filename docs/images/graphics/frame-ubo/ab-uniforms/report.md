# Same-binary individual uniform control

Engine SHA256: `CF457BF06DEEFC39DF0661808AA289974099000C94B64DA9FE6379BCDE5FAF07`.

1920x1080 output, fixed camera sweep, 14 passive NPCs, vsync/governor off. Each frame completes GPU work after presentation for conservative wall timings. All metadata records an empty concurrent-game list. GPU pass time is the primary comparison.

| Tier | Map | Avg ms | FPS | p95 | p99 | GPU ms | Draws | Tris K | CPU update | CPU submit |
|---|---|---|---|---|---|---|---|---|---|---|
| Medium | 2 | 14.71 | 68 | 16.84 | 17.35 | 11.57 | 778 | 1467 | 0.101 | 2.53 |
| High | 2 | 18.56 | 54 | 20.66 | 21.19 | 15.28 | 815 | 1579 | 0.105 | 2.831 |

GPU pass milliseconds:

| Tier | Map | Shadow | World | Enemy | Sky | Fx | Vm | Post |
|---|---|---|---|---|---|---|---|---|
| Medium | 2 | 0.84 | 5.36 | 0.98 | 0.35 | 0.01 | 0.49 | 3.55 |
| High | 2 | 1.09 | 7.92 | 1.09 | 0.47 | 0.01 | 0.6 | 4.09 |

Load and upload accounting:

| Tier | Map | Build ms | Mesh upload KiB | Cumulative texture upload MiB |
|---|---|---|---|---|
| Medium | 2 | 2660.2 | 62320 | 221 |
| High | 2 | 2838.5 | 62320 | 221 |

Resident VRAM is unavailable on this driver. Upload bytes are cumulative and exclude render targets; they are not resident memory. Scanned-material residency logs describe texture payload allocations separately.
