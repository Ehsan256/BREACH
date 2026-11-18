# Same-binary night sky comparison

Engine SHA256: `DA051C3EC33EF3894535A3DAA62B4E5F769C922A2A422CA7AA48E4E22990599E`.

1920x1080 output, fixed camera sweep, 14 passive NPCs, vsync/governor off. Each frame completes GPU work after presentation for conservative wall timings. All metadata records an empty concurrent-game list. GPU pass time is the primary comparison.

| Tier | Map | Avg ms | FPS | p95 | p99 | GPU ms | Draws | Tris K | CPU update | CPU submit | GPU delta | World delta |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Medium | 3 | 13.83 | 72 | 15.19 | 15.75 | 11.25 | 787 | 1415 | 0.101 | 1.955 | -0.68 | -0.02 |

GPU pass milliseconds:

| Tier | Map | Shadow | World | Enemy | Sky | Fx | Vm | Post |
|---|---|---|---|---|---|---|---|---|
| Medium | 3 | 1.08 | 5.06 | 0.67 | 0.31 | 0.5 | 0.47 | 3.16 |

Load and upload accounting:

| Tier | Map | Build ms | Mesh upload KiB | Cumulative texture upload MiB |
|---|---|---|---|---|
| Medium | 3 | 249.0 | 65180 | 164 |

Resident VRAM is unavailable on this driver. Upload bytes are cumulative and exclude render targets; they are not resident memory. Scanned-material residency logs describe texture payload allocations separately.
