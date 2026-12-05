# Performance

Seed 42, Windows Release, 1920 × 1080, Core i7-11370H and GTX 1650 Max-Q.
Flyovers disable VSync, warm the scene and time the moving pass with gameplay
actors disabled. The live street benchmark runs with VSync off and gameplay
active. Use `--seed 42 --street-benchmark --shot PATH` for the 180 m downtown
pass at 9 m/s. It averaged 20 active traffic cars and about 40 pedestrians.

On the RTX 3050 Laptop GPU at 1920 × 1080, the seed 42 pass went from
75 FPS with a 16.08 ms p99 to 76 FPS with a 15.64 ms p99 after the
relief, haze, lake and cumulus changes. Cloud rendering averaged 0.56 ms
before and 0.54 ms after. These are individual runs on the same laptop.

With the playtest changes, the same RTX 3050 street pass averaged 75 FPS
at 1920 × 1080 with 20 active traffic cars and 40 pedestrians. Frame time
averaged 13.28 ms with a 15.27 ms p99 and a 16.03 ms maximum. Opaque meshes
averaged 5.25 ms and their shadows took 3.76 ms. The clouds averaged
0.61 ms. The seed 42 world plan built in 4.05 s in Release and 5.65 s
in Debug in the isolated planning test.

On the same GPU, the 520 m/s mainland descent averaged 115 FPS with a
20.95 ms p99. Its final kilometre averaged 70 FPS with a 23.08 ms p99.
Streaming averaged 1.16 MiB of uploads per frame in that last kilometre,
with a 12.13 MiB peak. [Descent capture](checkpoints/116a-descent.png).

With the metro land-cover map and far-tile fades, the RTX 3050 street pass
measured 73 FPS at 1920 × 1080 with a 17.04 ms p99 and a single 60.76 ms
maximum. A repeat measured 74 FPS with a 15.54 ms p99 and a 16.35 ms
maximum. The final run measured 74 FPS with a 15.60 ms p99 and a
16.50 ms maximum. The final mainland descent run averaged 110 FPS with a
20.07 ms p99. The last kilometre averaged 68 FPS with a 24.09 ms p99.
Its largest upload was 12.13 MiB. The isolated plan test took 4.06 s
in Release and 5.41 s in Debug.

With the baked tree silhouettes and filtered canopy colour, the seed 42
RTX 3050 street pass averaged 74 FPS at 1920 × 1080 with a 15.89 ms p99
and 17.12 ms maximum. The GPU plant pass averaged 1.90 ms. The isolated
plan test took 4.03 s in Release and 5.63 s in Debug. The mainland descent
averaged 109 FPS with a 21.93 ms p99. Its last kilometre averaged 67 FPS
with a 24.18 ms p99 and a 12.13 MiB peak upload.

At the same seed 42 lake camera and 1280 × 720, the GPU plant pass measured
5.14 ms before the canopy handoff and 2.24–2.59 ms after. Drawn plant
instances dropped from 43,139 to 9,349. These are capture-frame timings.
Some far terrain was still streaming in the after captures. The 300 km
view used terrain canopy shading with zero plant instances. The 1080p live
street pass averaged 75 FPS with a 15.78 ms p99.

| Street run | FPS | Frame ms avg / p99 / max | GPU ms avg | Mesh pass ms avg |
| --- | ---: | ---: | ---: | ---: |
| Baseline with capture | 45 | 21.98 / 25.88 / 33.38 | 21.81 | 12.74 |
| Baseline repeat | 44 | 22.96 / 28.11 / 29.31 | 22.81 | 13.40 |
| Early depth for stable opaque cells | 59 | 17.08 / 21.59 / 23.59 | 16.93 | 7.55 |
| Early depth, nearest bounds first | 61 | 16.39 / 19.95 / 23.94 | 16.23 | 7.09 |
| With look and play changes | 61 | 16.43 / 20.04 / 34.37 | 16.29 | 7.31 |
| Budgeted streaming and depth pre-pass | 62 | 16.20 / 18.83 / 26.82 | 16.06 | 7.21 |
| Shared near and far building placements | 62 | 16.04 / 18.71 / 28.32 | 15.90 | 7.00 |

The street runs peaked at two pending cells and about 180 MiB of resident cell
meshes. Mesh drawing was the largest GPU cost. The shared-placement wide
megacity capture drew 4.39 million triangles at 1280 ? 720.
The earlier street run's 34.37 ms frame
occurred at world x/z (-261.0, -145.2). Power state was not recorded.

| Pass | Speed | FPS | Frame ms avg / p99 / max | Pending cells peak | Cell meshes peak |
| --- | ---: | ---: | ---: | ---: | ---: |
| Home town and shoreline | 180 m/s | 72 | 13.95 / 23.08 / 25.90 | 6 | 209.0 MiB |
| Mainland megacity | 650 m/s | 97 | 10.29 / 20.26 / 30.79 | 30 | 19.3 MiB |
| Megacity descent, before layout updates | 520 m/s | 75 | 13.33 / 32.08 / 39.12 | 1010 | 190.4 MiB |
| Megacity descent, with layout updates | 520 m/s | 68 | 14.71 / 33.11 / 36.48 | 1032 | 185.3 MiB |
| Megacity descent, budgeted streaming and depth pre-pass | 520 m/s | 79 | 12.70 / 24.12 / 42.50 | 61 | 217.4 MiB |
| Megacity descent, connected boroughs | 520 m/s | 82 | 12.23 / 23.89 / 39.41 | 62 | 218.1 MiB |
| Prior ring road, 3.2 m over the road | 22 m/s | 44 | — / 27.70 / 36.87 | 3 | 151.7 MiB |

The fixed-detail street run meets 60 FPS and p99 below 28 ms. On the budgeted descent, GPU mesh drawing averaged 9.87 ms and peaked at
18.15 ms at p99. Over the final kilometre it averaged 15.06 ms, and streaming
handed the renderer 2.16 MiB per frame on average (12.47 MiB peak). That stretch
averaged 20.44 ms per frame and included a 42.50 ms spike. The run used the
borough layout under development. With the finished layout, the final kilometre
averaged 19.58 ms per frame and 2.06 MiB per frame dispatched to the renderer,
with an 11.17 MiB upload peak. The steady-state view ranges are unchanged.
Use `--seed 42 --region 1 --view megacity --flyover-descent --shot PATH` for the
descent from 1,550 m to 120 m above the city centre's ground elevation.

Seed 42 megacity startup took 10.07 s at baseline and 9.04 s after removing
redundant coarse meshes during loading. With the layout updates, the first
presented gameplay frame took 9.89 s. World and gameplay data took 4.39 s, and
initial streaming and presentation took 4.26 s. Reproduce with
`--region 1 --view megacity --play --frames 1350`. Parallel railway, plot and
track planning and a coarse first pass over the outer skyline brought startup to
8.32 s on the same route. The plan took 2.98 s and initial far coverage was ready
2.15 s into streaming. The game presents with the nearest detailed cells and
coarse outer coverage, then refines the outer skyline during play. The target
is 5.5 s. A repeat with the finished borough layout reached the first presented
frame in 8.09 s, with the plan ready in 3.03 s and far coverage ready 2.07 s into
initial streaming.

On the RTX 3050 Laptop GPU, the next seed 42 comparison timed the first
presented gameplay frame with `--play --frames 1`. The default town went from
24.92 s to 7.01 s and the mainland megacity from 24.94 s to 4.96 s with
`--region 1 --view megacity`. Initial streaming and presentation took 1.07 s
and 1.03 s respectively. The regional plans took 4.96 s and 2.93 s.

At 8 km/s, the mainland descent averaged 157 FPS at 1920 × 1080 with a
14.67 ms p99. The camera reaches the city while the detailed cells are still
loading. [Frame during the handoff](checkpoints/137-fast-fade-1.png).
The live street pass at the same resolution averaged 75 FPS with a 16.03 ms
p99. [Street capture](checkpoints/137-street.png).

Run `--seed 42 --flyover --shot PATH` and add `--view megacity` for the
megacity. The road run used a temporary camera along 1 km from arc length
120 m. Pending cells include queued work, generation and meshes awaiting
upload. Coarse cells covered by a far tile enter the queue in nearest-first
batches. Far mesh uploads have a separate allowance, and the depth pre-pass
uses the same coverage masks as shading. Mesh memory counts resident vertex,
index and instance data.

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
