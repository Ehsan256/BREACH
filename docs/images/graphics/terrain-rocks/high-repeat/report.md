# Same-binary HIGH terrain and rocks enabled repeat

Engine SHA256: `C965D7A2DC430D97C4C5BD58B6BA999FA51A864CE8742DD3BE56CCF0A4A5690C`.

1920x1080 output, fixed camera sweep, 14 passive NPCs, vsync/governor off. Each frame completes GPU work after presentation for conservative wall timings. All metadata records an empty concurrent-game list. GPU pass time is the primary comparison.

| Tier | Map | Avg ms | FPS | p95 | p99 | GPU ms | Draws | Tris K | CPU update | CPU submit | GPU delta | World delta |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| High | 0 | 15.19 | 66 | 16.87 | 17.73 | 12.86 | 705 | 1371 | 0.101 | 1.903 | 0.06 | 0.01 |
| High | 1 | 15.29 | 65 | 16.45 | 17.18 | 13.12 | 678 | 1374 | 0.102 | 1.771 | 0.03 | -0.1 |
| High | 2 | 19.43 | 51 | 23.02 | 24.15 | 16.09 | 812 | 1572 | 0.103 | 2.902 | 2.06 | 1.62 |
| High | 3 | 18.02 | 56 | 22.51 | 23.32 | 15.59 | 791 | 1415 | 0.102 | 2.047 | 0.67 | 0.4 |
| High | 4 | 16.9 | 59 | 18.89 | 20.46 | 15.03 | 402 | 832 | 0.106 | 1.477 | 0.29 | 0.16 |

GPU pass milliseconds:

| Tier | Map | Shadow | World | Enemy | Sky | Fx | Vm | Post |
|---|---|---|---|---|---|---|---|---|
| High | 0 | 1.35 | 4.97 | 0.74 | 0.55 | 0.83 | 0.58 | 3.84 |
| High | 1 | 1.21 | 4.88 | 0.99 | 0.49 | 0.83 | 0.6 | 4.11 |
| High | 2 | 1.5 | 8.34 | 0.84 | 0.49 | 0.02 | 0.61 | 4.28 |
| High | 3 | 1.68 | 6.76 | 0.87 | 0.44 | 1.14 | 0.6 | 4.11 |
| High | 4 | 0 | 9.32 | 0.65 | 0.03 | 0 | 0.58 | 4.45 |

Load and upload accounting:

| Tier | Map | Build ms | Mesh upload KiB | Cumulative texture upload MiB |
|---|---|---|---|---|
| High | 0 | 232.8 | 57876 | 164 |
| High | 1 | 191.2 | 56087 | 164 |
| High | 2 | 2652.9 | 62384 | 218 |
| High | 3 | 217.4 | 65180 | 218 |
| High | 4 | 138.9 | 51840 | 219 |

Resident VRAM is unavailable on this driver. Upload bytes are cumulative and exclude render targets; they are not resident memory. Scanned-material residency logs describe texture payload allocations separately.
