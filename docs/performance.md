# Performance

Seed 42, Windows Release, 1920 × 1080, Core i7-11370H and GTX 1650 Max-Q.
Flyovers disable VSync, warm the scene and time the moving pass with gameplay
actors disabled. The live street benchmark runs with VSync off and gameplay
active. Use `--seed 42 --street-benchmark --shot PATH` for the 180 m downtown
pass at 9 m/s. It averaged 20 active traffic cars and about 40 pedestrians.

| Street run | FPS | Frame ms avg / p99 / max | GPU ms avg | Mesh pass ms avg |
| --- | ---: | ---: | ---: | ---: |
| Baseline with capture | 45 | 21.98 / 25.88 / 33.38 | 21.81 | 12.74 |
| Baseline repeat | 44 | 22.96 / 28.11 / 29.31 | 22.81 | 13.40 |

Both street runs peaked at two pending cells and 179.5 MiB of resident cell
meshes. Mesh drawing was the largest GPU cost. Power state was not recorded.

| Pass | Speed | FPS | Frame ms avg / p99 / max | Pending cells peak | Cell meshes peak |
| --- | ---: | ---: | ---: | ---: | ---: |
| Home town and shoreline | 180 m/s | 65 | 15.46 / 24.99 / 27.54 | 7 | 209.0 MiB |
| Mainland megacity | 650 m/s | 98 | 10.16 / 19.91 / 34.84 | 28 | 19.3 MiB |
| Prior ring road, 3.2 m over the road | 22 m/s | 44 | — / 27.70 / 36.87 | 3 | 151.7 MiB |

Both flyovers meet 60 FPS and p99 below 28 ms. The road misses 60 FPS.

Run `--seed 42 --flyover --shot PATH` and add `--view megacity` for the
megacity. The road run used a temporary camera along 1 km from arc length
120 m. Pending cells include queued work, generation and meshes awaiting
upload. Mesh memory counts resident vertex, index and instance data.

## Earlier measurements

- **Road bottleneck.** At 42 FPS, the GPU averaged 23.49 ms, including
  14.00 ms for mesh drawing and 4.55 ms for plants. Two cells were pending at peak.
- **Foliage depth pass and baked leaf patterns.** Close-up tree cost fell from
  6?8 ms to 1?2 ms.
- **Tree crowns.** Simpler meshes cut plant GPU time from 4.95 to 3.52 ms
  on the road and 3.82 to 2.19 ms in the home flyover. FPS rose from 41 to 44
  and 56 to 61 respectively.
- **Coarse-first streaming.** On the former 65 km megacity route, the
  queue fell from 1,232 to 41, mesh memory from 293.3 to 25.9 MiB and p99
  from 26.32 to 19.03 ms. FPS went from 83 to 79.
- **Startup.** The prior megacity reached gameplay in 8.51 s against
  a 5.5 s target (`--seed 42 --region 1 --view megacity --play --frames 720`).
