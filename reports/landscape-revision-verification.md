# Landscape revision verification

Implementation follows [the plan](landscape-revision-plan.md). Precision findings are in [the report](far-world-precision.md). Evidence is stored locally under .tmp/landscape-revision/.

## Results

| Step | Result and evidence |
|---|---|
| 139 building fades | Complementary opaque masks remain. The finer LOD casts shadows throughout a transition; the coarser receiver gets additional lookup slack. Daylight fade frames 3/4/5 and night frame 4 were inspected without obvious transient building darkening. These moving samples are qualitative, not an exhaustive luminance proof. |
| 140 grass | Planting pitch reduced from 1.28 m to 0.8 m, with wider overlapping cards, fewer omitted tufts and fuller subpixel coverage. Inspected grass-dense.png at eye level and meadow.png above it. |
| 141 trees | Middle/far tree representations use shared baked side/top atlas layers. Detailed close trees remain. Tree distance/cell switches, side/top selection, canopy cutoff and baked leaf sampling no longer dither. Inspected trees-final.png. Clean representation switches can pop, a tradeoff requested by disabling dithering. |
| 142 cities/highways | Seeds42/43 each have26 compact planned metros, capped at6.5km radius instead of39.5km. Population targets lowered; they are planning inputs, not guaranteed occupancy. More small settlements and rural/suburban/Victorian mixes are scattered through deterministic tile generation. Intercity outer roads use highway width/type. Primary city placement requires a terrain-routed highway spur; additional cities are sited along highways. Both seeds pass a check that every metro centre has a highway within300m and is on dry ground. This does not constitute a complete driving traversal or proof of a single connected motorway component across separate islands. |
| 143 precision | Report delivered; coordinate representation, conversions and physics precision were not altered. |

## Checks

Debug and Release builds completed with the existing installed MinGW libstdc++ duplicate-section linker warnings. Focused Release world, towns, highway and plants passed. Debug regions, highway and plants passed. Far rendering passed in both configurations after updating the tests to permit sparse parking in unpaved districts and shorter compact-city skylines. Final region/far checks after the connected-city placement change passed2/2 in Release (57.94s) and2/2 in Debug (77.80s), recorded in settlements-final-*.log. git diff --check passed.

The larger world now includes smaller cities rather than the previous continuous metropolis. The sampled remote seed42 primary had approximately289,000 estimated residential capacity against its650,000 planning target; population simulation was not added. The 10km city screenshot shows a smaller footprint surrounded by countryside, but a cloud obscures much of that view. The regional map was also inspected.

## Performance settings and measurements

RTX3050 Laptop GPU, NVIDIA OpenGL4.6, Release, seed42 home region, default rendering features, time60,1920x1080, vsync off. The street benchmark after the rendering changes, before the final connected-city site correction, ran without concurrent game/tests/builds:1455 frames,73FPS average,13.75ms average,16.12ms p99,28.31ms maximum. Average GPU total13.71ms,plants1.74ms;198.2MiB peak cells,125.6MiB peak far terrain,16.23MiB peak geometry handoff and4.23MiB peak actual GPU upload. Traffic and40 pedestrians were active. The earlier baseline was75FPS,13.34ms average and15.82ms p99; the100FPS target remains unmet. This is a small slowdown, not a measured performance improvement.

The daylight flyover at the same seed/time/resolution ran alongside CPU checks:89FPS,11.28ms average,19.28ms p99. Treat it as visual streaming evidence, not a controlled performance comparison. Night captures used time480. Static grass and tree views were1280x720; their single-frame timings are in the individual logs and are not benchmark distributions.

## Preserved work and limitations

Pre-existing uncommitted broad skyline work in src/world_far.cpp and tests/test_far.cpp is retained. The parking regression adjustment is included in step142. The earlier broad-skyline source and its new test remain uncommitted, including the shorter-skyline expectation used in this verification. No full test-suite rerun was performed; the prior run had Windows initialization failures unrelated to assertions. Live interactive visual verification remains unavailable in this runner; graphics captures used --shot, which suppresses game audio. No background game is intentionally left running.
