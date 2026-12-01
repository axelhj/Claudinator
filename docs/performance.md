# Performance

Stage 75 reference from 2026-12-01, seed 42. Windows Release build at 1920 × 1080 on an
Intel Core i7-11370H and GeForce GTX 1650 Max-Q. The flyover harness disables VSync,
warms the scene before moving, and records the moving pass with gameplay actors disabled.

| Pass | Speed | FPS | Frame ms avg / p99 / max | Pending cells peak | Cell meshes peak |
| --- | ---: | ---: | ---: | ---: | ---: |
| Home ring road, 3.2 m above the road, 1.0 km | 22 m/s | 42 | 23.60 / 28.15 / 34.21 | 2 | 162.3 MiB |
| Home town and shoreline, 160 m above plaza, 3.6 km | 180 m/s | 57 | 17.61 / 27.19 / 35.07 | 6 | 222.7 MiB |
| Region 1 metro, hills and coast, about 65 km | 650 m/s | 79 | 12.59 / 19.03 / 24.29 | 41 | 25.9 MiB |
| Same metro route before coarse-first streaming | 650 m/s | 83 | 12.00 / 26.32 / 50.39 | 1,232 | 293.3 MiB |

The metro pass flies about 540 m above the highest sampled terrain on its route. Pending
counts queued and generating jobs plus meshes waiting for the world's upload budget. Cell mesh
memory covers resident vertex, index and instance data. Far tiles, GPU upload queues and
meshes retained for fades are outside those counters. At the final settled view, the
counts at LOD 0 / 1 / 2 were 8 / 60 / 1,228 on the road, 8 / 59 / 1,221 on the home pass
and 0 / 0 / 78 on the metro pass.

- **Close to the ground:** the road pass drew 3.73 million triangles per frame on average,
  compared with 1.47 million on the home flyover and 0.93 million on the metro pass. Its GPU
  averaged 23.49 ms, including 14.00 ms for mesh drawing and 4.55 ms for plants. The queue
  peaked at two cells. Drawing the scene was the bottleneck in this pass.
- **Metro streaming:** the same route cut the peak queue from 1,232 to 41 and cell mesh
  memory from 293 to 26 MiB. The newer pass drew more distant geometry, averaged 79 FPS
  and improved p99 by 7.3 ms. One earlier coarse-flight run hit a 232 ms stall, so the max
  from any single pass is sensitive to interruptions.
- **Targets:** the home and road passes missed 60 FPS. All three current passes met
  p99 < 33 ms. The timed metro startup reached its first gameplay frame in 8.51 s
  against a 5.5 s target.

Run the home pass with `--seed 42 --flyover --shot PATH` and add `--region 1 --view metro`
for the metro pass. Use `--seed 42 --region 1 --view metro --play --frames 720` to time
startup. The close pass used the same frame counter with a temporary test camera following
the first kilometre of the ring road after arc length 120 m, looking 35 m ahead.
