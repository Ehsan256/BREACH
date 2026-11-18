# Same-binary complete shared frame block

Engine SHA256: `CF457BF06DEEFC39DF0661808AA289974099000C94B64DA9FE6379BCDE5FAF07`.

1920x1080 output, fixed camera sweep, 14 passive NPCs, vsync/governor off. Each frame completes GPU work after presentation for conservative wall timings. All metadata records an empty concurrent-game list. GPU pass time is the primary comparison.

| Tier | Map | Avg ms | FPS | p95 | p99 | GPU ms | Draws | Tris K | CPU update | CPU submit | GPU delta | World delta |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Medium | 2 | 15 | 67 | 16.95 | 17.57 | 11.82 | 778 | 1467 | 0.101 | 2.529 | 0.25 | 0.16 |
| High | 2 | 18.84 | 53 | 20.74 | 21.34 | 15.56 | 815 | 1579 | 0.102 | 2.838 | 0.28 | 0.2 |

GPU pass milliseconds:

| Tier | Map | Shadow | World | Enemy | Sky | Fx | Vm | Post |
|---|---|---|---|---|---|---|---|---|
| Medium | 2 | 0.85 | 5.52 | 1 | 0.35 | 0.01 | 0.49 | 3.59 |
| High | 2 | 1.11 | 8.12 | 1.11 | 0.48 | 0.01 | 0.61 | 4.13 |

Load and upload accounting:

| Tier | Map | Build ms | Mesh upload KiB | Cumulative texture upload MiB |
|---|---|---|---|---|
| Medium | 2 | 2568.2 | 62320 | 221 |
| High | 2 | 2816.6 | 62320 | 221 |

Resident VRAM is unavailable on this driver. Upload bytes are cumulative and exclude render targets; they are not resident memory. Scanned-material residency logs describe texture payload allocations separately.
