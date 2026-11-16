# Same-binary cactus and water enabled

Engine SHA256: `8A3337132135EB52A226E8ED6961DD384C5659CB87919C1C06B7BC1EFD982F45`.

1920x1080 output, fixed camera sweep, 14 passive NPCs, vsync/governor off. Each frame completes GPU work after presentation for conservative wall timings. All metadata records an empty concurrent-game list. GPU pass time is the primary comparison.

| Tier | Map | Avg ms | FPS | p95 | p99 | GPU ms | Draws | Tris K | CPU update | CPU submit | GPU delta | World delta |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Medium | 2 | 14.97 | 67 | 18.12 | 18.68 | 11.83 | 778 | 1467 | 0.103 | 2.5 | 0.34 | 0.16 |
| High | 2 | 18.69 | 54 | 21.88 | 22.97 | 15.4 | 815 | 1579 | 0.101 | 2.849 | 0.13 | 0.06 |

GPU pass milliseconds:

| Tier | Map | Shadow | World | Enemy | Sky | Fx | Vm | Post |
|---|---|---|---|---|---|---|---|---|
| Medium | 2 | 0.85 | 5.47 | 1 | 0.35 | 0.01 | 0.5 | 3.63 |
| High | 2 | 1.1 | 7.98 | 1.1 | 0.48 | 0 | 0.6 | 4.13 |

Load and upload accounting:

| Tier | Map | Build ms | Mesh upload KiB | Cumulative texture upload MiB |
|---|---|---|---|---|
| Medium | 2 | 2638.3 | 62320 | 221 |
| High | 2 | 2944.0 | 62320 | 221 |

Resident VRAM is unavailable on this driver. Upload bytes are cumulative and exclude render targets; they are not resident memory. Scanned-material residency logs describe texture payload allocations separately.
