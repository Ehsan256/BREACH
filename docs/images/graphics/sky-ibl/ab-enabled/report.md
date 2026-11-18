# Same-binary sky/weather/IBL comparison

Engine SHA256: `DA051C3EC33EF3894535A3DAA62B4E5F769C922A2A422CA7AA48E4E22990599E`.

1920x1080 output, fixed camera sweep, 14 passive NPCs, vsync/governor off. Each frame completes GPU work after presentation for conservative wall timings. All metadata records an empty concurrent-game list. GPU pass time is the primary comparison.

| Tier | Map | Avg ms | FPS | p95 | p99 | GPU ms | Draws | Tris K | CPU update | CPU submit | GPU delta | World delta |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Medium | 2 | 12.81 | 78 | 14.42 | 14.8 | 10.04 | 727 | 1349 | 0.098 | 2.155 | -0.79 | 0.43 |

GPU pass milliseconds:

| Tier | Map | Shadow | World | Enemy | Sky | Fx | Vm | Post |
|---|---|---|---|---|---|---|---|---|
| Medium | 2 | 0.82 | 3.99 | 0.97 | 0.36 | 0 | 0.49 | 3.41 |

Load and upload accounting:

| Tier | Map | Build ms | Mesh upload KiB | Cumulative texture upload MiB |
|---|---|---|---|---|
| Medium | 2 | 851.0 | 40095 | 205 |

Resident VRAM is unavailable on this driver. Upload bytes are cumulative and exclude render targets; they are not resident memory. Scanned-material residency logs describe texture payload allocations separately.
