# Same-binary original cactus and pond control

Engine SHA256: `8A3337132135EB52A226E8ED6961DD384C5659CB87919C1C06B7BC1EFD982F45`.

1920x1080 output, fixed camera sweep, 14 passive NPCs, vsync/governor off. Each frame completes GPU work after presentation for conservative wall timings. All metadata records an empty concurrent-game list. GPU pass time is the primary comparison.

| Tier | Map | Avg ms | FPS | p95 | p99 | GPU ms | Draws | Tris K | CPU update | CPU submit |
|---|---|---|---|---|---|---|---|---|---|---|
| Medium | 2 | 14.62 | 68 | 16.8 | 17.56 | 11.49 | 777 | 1469 | 0.102 | 2.508 |
| High | 2 | 18.52 | 54 | 20.84 | 21.8 | 15.27 | 812 | 1572 | 0.102 | 2.79 |

GPU pass milliseconds:

| Tier | Map | Shadow | World | Enemy | Sky | Fx | Vm | Post |
|---|---|---|---|---|---|---|---|---|
| Medium | 2 | 0.83 | 5.31 | 0.98 | 0.34 | 0.01 | 0.49 | 3.53 |
| High | 2 | 1.09 | 7.92 | 1.09 | 0.47 | 0.01 | 0.6 | 4.1 |

Load and upload accounting:

| Tier | Map | Build ms | Mesh upload KiB | Cumulative texture upload MiB |
|---|---|---|---|---|
| Medium | 2 | 2594.8 | 62384 | 218 |
| High | 2 | 2786.7 | 62384 | 218 |

Resident VRAM is unavailable on this driver. Upload bytes are cumulative and exclude render targets; they are not resident memory. Scanned-material residency logs describe texture payload allocations separately.
