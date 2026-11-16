# Same-binary HIGH native terrain control

Engine SHA256: `C965D7A2DC430D97C4C5BD58B6BA999FA51A864CE8742DD3BE56CCF0A4A5690C`.

1920x1080 output, fixed camera sweep, 14 passive NPCs, vsync/governor off. Each frame completes GPU work after presentation for conservative wall timings. All metadata records an empty concurrent-game list. GPU pass time is the primary comparison.

| Tier | Map | Avg ms | FPS | p95 | p99 | GPU ms | Draws | Tris K | CPU update | CPU submit |
|---|---|---|---|---|---|---|---|---|---|---|
| High | 0 | 15.11 | 66 | 16.95 | 17.58 | 12.8 | 705 | 1371 | 0.106 | 1.887 |
| High | 1 | 15.35 | 65 | 16.62 | 17.06 | 13.09 | 678 | 1374 | 0.104 | 1.869 |
| High | 2 | 16.98 | 59 | 18.69 | 19.26 | 14.03 | 754 | 1396 | 0.102 | 2.554 |
| High | 3 | 17.18 | 58 | 18.8 | 19.34 | 14.92 | 791 | 1415 | 0.103 | 1.903 |
| High | 4 | 16.57 | 60 | 17.57 | 17.98 | 14.74 | 402 | 832 | 0.103 | 1.492 |

GPU pass milliseconds:

| Tier | Map | Shadow | World | Enemy | Sky | Fx | Vm | Post |
|---|---|---|---|---|---|---|---|---|
| High | 0 | 1.35 | 4.96 | 0.74 | 0.55 | 0.82 | 0.58 | 3.81 |
| High | 1 | 1.4 | 4.98 | 0.75 | 0.49 | 0.83 | 0.58 | 4.07 |
| High | 2 | 1.33 | 6.72 | 0.9 | 0.49 | 0.01 | 0.58 | 4 |
| High | 3 | 1.36 | 6.36 | 1.16 | 0.41 | 1.09 | 0.6 | 3.94 |
| High | 4 | 0 | 9.16 | 0.62 | 0.03 | 0 | 0.56 | 4.37 |

Load and upload accounting:

| Tier | Map | Build ms | Mesh upload KiB | Cumulative texture upload MiB |
|---|---|---|---|---|
| High | 0 | 208.9 | 57876 | 164 |
| High | 1 | 192.0 | 56087 | 164 |
| High | 2 | 1467.7 | 40095 | 205 |
| High | 3 | 224.7 | 65180 | 205 |
| High | 4 | 138.3 | 51840 | 205 |

Resident VRAM is unavailable on this driver. Upload bytes are cumulative and exclude render targets; they are not resident memory. Scanned-material residency logs describe texture payload allocations separately.
