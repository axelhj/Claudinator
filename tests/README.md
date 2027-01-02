# Running tests

Build with `cmake --build --preset debug`; Debug keeps undefined-behaviour traps
and checked standard containers enabled. Run `ctest --preset debug-fast` during
iteration and `ctest --preset debug-full` before handing off generation or gameplay
changes. The `debug` test preset also selects full checks. Equivalent Release
presets are available. Fast aims for 30 seconds; measure on the target machine.

Fast checks include pure logic and explicit geometry fixtures, representative
crop rows, terrain/LOD math, bounded streaming coverage and upload policy, and
seeded gameplay invariants. Full adds reconstruction and broad regional capacity,
land-cover, mesh, vegetation and threaded generation sweeps. Case-level doctest
`full` suites distinguish expensive cases within mixed source files; CTest labels
select complete fast/full runs. Nothing is hidden from the full selection.

Four CTest groups share process-local plans for core planning, geometry, gameplay,
and regional streaming; cheap independent suites retain individual test names.
`TOWN_TEST_METRICS=1` prints plan construction time by seed and region. Fixtures
share const plans only; mutable physics and streaming worlds remain per test.
For targeted checks use `town_tests --source-file=*/tests/test_crops.cpp` or a
case filter. `--duration --reporters=xml --out=results.xml` records case costs and
assertion counts. Keep timing logs and captures in ignored scratch space.

## Shorter feature runs

Build only the target you need during iteration. For example, from a configured
Mac release tree, build and run related tests in one process to share the plan.

```bash
cmake --build .tmp/distribution/mac --target town_tests
runner=.tmp/distribution/mac/town_tests
TOWN_TEST_METRICS=1 "$runner" --duration '--test-case=quarry:*,wheel loader*'
"$runner" --full-world '--test-case=quarry:*,wheel loader*'
```

With a named `--test-case=` or `-tc=` filter, local tests using
`featurePlan42()` share a reference town with 320 cells (81.92 km) on each
side of the origin. This changes only the bounds passed to the usual generator.
The town centre stays at the same coordinates. Distant sites can move or drop
out, so use `plan42()` or an explicit regional frame for geography, capacity
and world-spanning routes. Use `featurePlan42()` for a new local case only
after checking the same assertions in both modes.

Use `--full-world` for final case-filtered verification. CTest groups,
unfiltered runs, source-file filters alone, and `--test-suite=full` already
use the original world. These modes never change the game or its saves.

Run `ctest --preset release-benchmark` separately without competing tests or
builds to measure plan construction. Correctness tests have no plan wall-clock
budget. Measure rendering separately with street benchmarks and flyovers in
Release, including live traffic, pedestrians, detailed buildings and trees.

## Regression checklist

The [world and gameplay checklist](requirements.md) collects manual review prompts.
Keep the expected behaviour with its regression test when replacing a generator. Exercise
the default launch path and any additional paths where the requirement applies. For city
terrain, use `town::startRegion(seed, id)` to select the same area as normal play.
`planet(seed)[id]` alone selects the reference layout.

Run `ctest --preset release-full -R '^(requirements|urban_relief)$'` to verify registration
and inspect actual city grades on every continent. The fast preset checks seams, runway
plates and the distinction between reference and streamed fixtures. The requirements audit
checks every non-benchmark case runs exactly once and every name in
[required_cases.txt](required_cases.txt) remains registered. Keep one exact case name per
line there when retiring a tested prompt. For test-backed items before the visual review,
put the exact case name on its own indented line in backticks. A name check alone cannot
establish that the test exercises the right behaviour.

## Regional travel

The default game plans the player's province and up to three neighbours, depending
on proximity to the borders. A named view or explicit `--province X Z` uses the full
nine-province window. For a fixed legacy location pass `--reference-world`.

The following runs use seed 42 and exercise the live map, ticket machines
and regional handoffs. Run them from an ignored scratch directory with
`town` on your path. Each writes one PNG. A failed transfer returns an error.

```bash
town --headless --seed 42 --view province-crossing --shot motorway.png
town --headless --seed 42 --play --act atlas-rescue --shot sea.png
town --headless --seed 42 --play --act atlas-pass --shot summit.png
town --headless --seed 42 --play --mission 34 --act atlas-travel --shot desert.png
town --headless --seed 42 --play --mission 34 --act atlas-local --shot mainland.png
town --headless --seed 42 --province -16 -7 --play --view air-tickets --act travel-home --shot hub.png
```

The two drives check the landing position as soon as the car responds to
input. They also compare the rendered driver to the moving seat until the
capture finishes. A car on a slope can roll away from the original point.
Run `town_tests --test-case='map teleport: a visible driver*'` to include the
first-person camera and getting back out of the vehicle.

## Vehicle surfaces and aircraft shadows

- Run `ctest -R '^(vehicle_surfaces|cabins|shadow)$' --output-on-failure`
  from the configured build directory. The surface audit checks moving
  and parked meshes, steering angles and driver sightlines. It reports
  visible near-parallel faces within 1.5 mm that overlap by at least 40 mm².
  A report includes the model, variant, eye, triangle IDs, materials and
  coordinates. Visibility uses a ray to the overlap centre. Treat matches
  as candidates for inspection. The check cannot diagnose shader flicker.
- Use `town --garage-stage captures` to inspect the cockpit, rearward and
  exterior views. Look for `dash-0`, `rear-5`, `truck-back`, `flight-deck`
  and `overhead` in the output directory.
- Run `town --garage-stage shadows --view shadow-run` with Vulkan. The
  camera stays fixed as a widebody taxis and lifts off. Each live frame
  must match the same pose rendered after a shadow cache reset. A failure
  names the frame. Compare `live-N.png` with `refresh-N.png` in that directory.

## Tower styles and park paths

- Use `town --headless --seed 42 --building-stage towers --view towers` to
  compare seven high-rises in `towers/skyline.png`. Each style has a full
  view, an entrance detail and a crown detail. `towers/towers.csv` gives the
  building seeds, lot dimensions, floor counts and total heights in metres.
- Use `town --headless --seed 42 --province -15 15 --view greenway-junction --weather sunshine --short-draw-distance --shot greenway-junction.png`
  to inspect the gravel path as it meets the sidewalk. Check for grass
  poking through pavement on either side of the street. The `greenways:*`
  test samples the terrain triangles under nearby grass and rides the path.
  With the same seed and province, use `--view greenway-parking` to see the
  gravel approach to a car park and `--view greenway-ponds` for several
  ponds in one park. Both are included in `--view greenway-survey`.
  Inspect both sidewalk returns in `--view greenway-road` and the park
  crossing in `--view greenway-motorway`. Use `--view greenway-landing`
  for a close look at the paving where the right ramp meets the path.
  For rail, use `--seed 25 --province -8 18 --view greenway-rail` and
  follow the straight paths to the streets on either side of the tracks.

## Destruction performance

Run `town --headless --seed 42 --profile-blasts --render-scale 100 --shot impacts.png`
in Release. After the first staged explosion has loaded, nine more bombs land
12 m apart at five per simulated second. The camera stays fixed for 180 frames
at a simulation step of 1/30 s. The report uses real elapsed frame times and
includes mesh replacement, fire spread and particle updates. This is a spectator
run with no traffic or player input. Use the street benchmark for live play.

For a fixed comparison, run `town --headless --seed 42 --profile-view --view fire-dust --render-scale 100 --shot dust.png`.
Repeat with `fire-dust-seven` for an elevated view or `fire-bomb-after` for smoke.
Replace `--profile-view` with `--check-street-cull` to compare pixels including
freshly rendered shadows with and without building culling.

## Street visibility and distant forests

- Use `town --headless --seed 42 --view housing-survey --check-street-cull --shot housing.png`
  to compare the same loaded scene with street culling off and on. Both draws
  rebuild the shadow cascades. The comparison reports changed pixels and
  submitted triangles. A difference fails the run and saves the two images
  with `-reference` and `-culled` suffixes. Repeat with `--view stone-survey`.
- Use `--view market-street --profile-view` with a headless shot to measure
  180 settled frames. Repeat with `--off street-cull`. Include `--render-scale 100`
  in both runs to keep the pixel count fixed.
- Use `town --headless --seed 42 --view treeline-survey --tree-season autumn --shot woods.png`
  for three views of the same hillside, followed by two views of a high
  mountain road. Compare with `--off distant-forest` at the same time and
  season. The `distant forest:*` tests compare generated silhouettes to
  actual trunk positions across 64 local cells. Use `--view forest-transition`
  to keep the framing fixed as the camera moves from 3.05 to 5.73 km away.
- Use `--view treeline-shelf`, `--view treeline-slope` and `--view treeline-air`
  with seed 42 to compare the same upland grass boundary on foot, on a
  nearby hillside and from the air. The camera follows the terrain grade
  so changes to tree density or material do not change the framing.
- Use `--view pool-survey` for near and aerial lake checks, and
  `--view bridge-survey` for regional rail and road earthworks.
