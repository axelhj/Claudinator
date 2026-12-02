# Performance

Stage 75 reference from 2026-12-01, seed 42. Windows Release build at 1920 × 1080 on an
Intel Core i7-11370H and GeForce GTX 1650 Max-Q. The flyover harness disables VSync,
warms the scene before moving, and records the moving pass with gameplay actors disabled.

| Pass | Speed | FPS | Frame ms avg / p99 / max | Pending cells peak | Cell meshes peak |
| --- | ---: | ---: | ---: | ---: | ---: |
| Home ring road, 3.2 m above the road, 1.0 km | 22 m/s | 42 | 23.60 / 28.15 / 34.21 | 2 | 162.3 MiB |
| Home town and shoreline, 160 m above plaza, 3.6 km | 180 m/s | 57 | 17.61 / 27.19 / 35.07 | 6 | 222.7 MiB |
| Region 1 megacity, hills and coast, about 65 km | 650 m/s | 79 | 12.59 / 19.03 / 24.29 | 41 | 25.9 MiB |
| Same megacity route before coarse-first streaming | 650 m/s | 83 | 12.00 / 26.32 / 50.39 | 1,232 | 293.3 MiB |

The megacity pass flies about 540 m above the highest sampled terrain on its route. Pending
counts queued and generating jobs plus meshes waiting for the world's upload budget. Cell mesh
memory covers resident vertex, index and instance data. Far tiles, GPU upload queues and
meshes retained for fades are outside those counters. At the final settled view, the
counts at LOD 0 / 1 / 2 were 8 / 60 / 1,228 on the road, 8 / 59 / 1,221 on the home pass
and 0 / 0 / 78 on the megacity pass.

- **Close to the ground:** the road pass drew 3.73 million triangles per frame on average,
  compared with 1.47 million on the home flyover and 0.93 million on the megacity pass. Its GPU
  averaged 23.49 ms, including 14.00 ms for mesh drawing and 4.55 ms for plants. The queue
  peaked at two cells. Drawing the scene was the bottleneck in this pass.
- **Megacity streaming:** the same route cut the peak queue from 1,232 to 41 and cell mesh
  memory from 293 to 26 MiB. The newer pass drew more distant geometry, averaged 79 FPS
  and improved p99 by 7.3 ms. One earlier coarse-flight run hit a 232 ms stall, so the max
  from any single pass is sensitive to interruptions.
- **Targets:** the home and road passes missed 60 FPS. All three current passes met
  p99 < 33 ms. The timed megacity startup reached its first gameplay frame in 8.51 s
  against a 5.5 s target.

Run the home pass with `--seed 42 --flyover --shot PATH` and add `--region 1 --view megacity`
for the megacity pass. Use `--seed 42 --region 1 --view megacity --play --frames 720` to time
startup. The close pass used the same frame counter with a temporary test camera following
the first kilometre of the ring road after arc length 120 m, looking 35 m ahead.

## Tree mesh comparison

Seed 42 on the same hardware and routes. The detailed tree crowns use fewer triangles.
The tree model switches to medium detail at 102 m and a solid crown at 270 m.

| Pass | FPS before → after | p99 ms before → after | GPU plants ms before → after | Drawn triangles per frame before → after |
| --- | ---: | ---: | ---: | ---: |
| Ring road, 22 m/s, 3.2 m above the road | 41 → 44 | 29.20 → 27.70 | 4.95 → 3.52 | 3.77 → 3.21 M |
| Home flyover, 180 m/s, 160 m above plaza | 56 → 61 | 27.92 → 25.78 | 3.82 → 2.19 | 1.49 → 1.03 M |

Road cell loading peaked at three pending jobs and 151.7 MiB before and after the
change. The home queue peaked at seven and memory stayed near 209 MiB. The road
retest peaked at 36.87 ms and the first pass had a single 658.62 ms stall.

The stage 80 home flyover averaged 62 FPS, 16.14 ms per frame and 25.74 ms at p99.
The queue peaked at seven cells and resident cell meshes peaked at 208.9 MiB.

## Expanded regions and connected megacity

Seed 42 on the same hardware and scripted Release routes after the regional expansion and
far skyline changes. The close-to-ground ring-road pass above is the latest road reference.

| Pass | Speed | FPS | Frame ms avg / p99 / max | Pending cells peak | Cell meshes peak |
| --- | ---: | ---: | ---: | ---: | ---: |
| Home town and shoreline | 180 m/s | 61 | 16.33 / 26.21 / 28.54 | 7 | 208.9 MiB |
| Region 1 megacity, hills and coast | 650 m/s | 72 | 13.96 / 20.73 / 93.70 | 43 | 26.3 MiB |

Both passes met the 60 FPS and 33 ms p99 targets. The megacity reference above averaged
79 FPS at 0.93 million triangles per frame. The new pass averaged 1.07 million and had one
worst frame of 93.70 ms. The queue and peak cell mesh memory stayed close to the reference.

## Shared mainland

Release flyovers for seed 42 on the GTX 1650 after moving the megacity and the
starting town onto the same mainland. The megacity route follows the new site, so its
results describe that route.

| Pass | Speed | FPS | Frame ms avg / p99 / max | Pending cells peak | Cell meshes peak |
| --- | ---: | ---: | ---: | ---: | ---: |
| Home town and shoreline | 180 m/s | 65 | 15.46 / 24.99 / 27.54 | 7 | 209.0 MiB |
| Mainland megacity | 650 m/s | 98 | 10.16 / 19.91 / 34.84 | 28 | 19.3 MiB |

Run the home pass with `--seed 42 --flyover --shot PATH` and add `--view megacity`
for the megacity pass.
