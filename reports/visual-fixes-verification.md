# Visual fixes verification

Plan: [visual-fixes-plan.md](visual-fixes-plan.md). Evidence: .tmp/visual-fixes/.

| Step | Changes and checks |
|---|---|
| 145 trees | All curved trunk segments share identical boundary rings in one fixed frame. The regression finds40 boundary edges at the two ends and no interior cracks. Pine bark ends below its foliage. Billboard colour is brighter and slightly warmer; the canopy handoff moved from1250–2200m to3250–4200m. Cell tree coverage already reaches5km. Inspected trunk.png and trunk-detail.png: continuous trunk silhouette without the reference image's slice gaps. |
| 146 character | Both knife views use forward/up alignment. A shared wind-up/cut/recovery curve gives a diagonal strike; tests verify its straight diagonal translation and the held blade direction. The upper thigh rings taper inside the pelvis and blend from pelvis skin weights. Inspected knife-first.png and knife-third.png: corrected held direction and integrated hip silhouette. Interactive strike playback was not manually observed; curve and animation tests passed. |
| 147 city outline | Each metro stores17 overlapping circles with radii0.3–1.5 district cells. Seeded world-space noise roughens their edges. Circular cutouts around excluded owner cells prevent square clipping at reserves. Placement, plots/parking, ground paving, urban atlas and map share the coverage query. Nuclei remain inside strong coverage. Seed/radius/overlap and cell-boundary continuity checks passed. Inspected the initial and final close city maps and the oblique aerial capture. |

## Verification

Debug and Release built successfully. Initial focused regions,far,plants,weapons,anim,human,urban_area suites passed7/7 in both builds. Release after the final city cutouts passed regions,far,map,urban_area4/4 in59.47s. Debug final cutout/boundary checks passed regions,urban_area2/2 in54.65s; final map/anim/urban_area rerun passed3/3. Added animation regression verifies a held knife points forward/up. The earlier uncommitted skyline experiment was also made aware of the new city mask; its far checks passed separately in Release (13.88s) and Debug (18.50s). That experiment's old minimum wall-count assertion was reduced to allow the curved mask to remove fringe masses; height and determinism assertions remain.

Source and new tests remain below400 lines. git diff --check passed. Existing MinGW libstdc++ duplicate-section linker warnings persist.

## Captures and performance

Reference images docs/treetops.png and docs/polys.png were inspected. Debug initial tree/knife captures and Release close trunk/aerial captures used seed42,time60,1280x720,default features. Graphics runs used --shot, which suppresses game audio. The close city map is a1024px image spanning17km, centred at(-24060.8,13074.6), with primary radius5307.2m.

Isolated Release street benchmark: RTX3050 Laptop GPU, NVIDIA OpenGL4.6,seed42/home,time60,1920x1080,default features,vsync off,live traffic and pedestrians.1331 frames;67FPS average,15.03ms mean,18.76ms p99,47.20ms max. Mean visible triangles1.90M;peak cells198.2MiB. Mean plant GPU2.46ms,total GPU14.96ms. This ran before the final reserve-edge cutouts. Earlier revision measured73FPS,13.75ms mean,16.12ms p99. The100FPS aim remains unmet; the extended tree visibility adds rendering cost.

## Repository and blockers

The user's running Release game initially locked town.exe. After the user agreed to close it, linking succeeded. No unrelated process was stopped. docs/INDEX.md is absent; the remaining exported descriptions were reviewed. Existing uncommitted src/world_far.cpp and tests/test_far.cpp are preserved separately; the skyline source also carries the small city-mask integration mentioned above. No full-suite rerun or live interactive approval was claimed.
