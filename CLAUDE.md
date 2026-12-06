# town — procedural coastal town (C++20 / OpenGL 4.6, no engine)

Read first: `docs/README.md` (the project, tech choices, how we work, what the user wants,
decisions, and the index) and `docs/ROADMAP.md` (known issues and next steps, the only step
list). Use the [docs index](docs/README.md#documentation) to find the articles a task
touches. For gameplay, see the [overview](docs/README.md#gameplay) and the [source
index](#where-things-are) below. Keep articles current and short, with no step history.

## Rules
- Never read `third_party/` or `build/` (incl. `build/*/_deps/`): vendored / generated.
- Files stay under 400 lines. Procedural code is pure (no GL) and unit-tested.
- Zero warnings (`-Wall -Wextra -Werror`); Debug adds UBSan trap + `_GLIBCXX_ASSERTIONS`.
- Randomness only via `rng::hash` / `Rng` (`src/rng.hpp`), never std distributions (not portable).
- Files are UTF-8 with CRLF line endings; keep both when editing.
- Give a full summary before handing the turn back whenever work wraps up or stops.
  Cover completed changes, verification, and anything outstanding. An interruption is
  an exception. When resuming after an interruption, briefly say where work left off.
- Make exactly one commit per completed numbered step or lettered substep.
  Tag `stage-N` at stage end. For Codex-assisted commits, add
  the Git trailer `Co-authored-by: Codex <codex@openai.com>`.

## How we work

- Use Bash for shell commands, prefer MSYS2.
- Treat feedback as feedback unless the user asks for
  action. Preserve existing wording and rules unless asked to change them. If two plausible
  readings would lead to different actions, ask one focused question before acting. Keep
  paused work paused until the user explicitly resumes it.
- The code is the documentation for specific implementation details. Keep docs focused on
  behavior, design decisions and pointers to relevant files.
- Measure Release performance at street level with live traffic, pedestrians, detailed
  buildings and trees. Aim for at least 100 FPS, with p99 frame time very close to the average.
  Use flyovers to check streaming.
- Documentation and plans are handled in an external tool. The current documentation and plan
  steps are located in docs. Read the INDEX.md to get a listing. Read individual markdown files
  initially using subagent build context for the main agent. Interview the user about next steps,
  how the plan steps can be grouped, suggest refinements if relevant and then build + verify using
  tests and by taking shots.

## Commands (Git Bash; MSYS2 Clang 21 + Ninja in `C:\msys64\mingw64\bin`)
```
cmake --preset debug   && cmake --build --preset debug     # build/debug/town.exe
cmake --preset release && cmake --build --preset release   # build/release/town.exe
ctest --preset debug                                       # doctest (town_tests.exe)
./build/debug/town.exe --seed 42 --view default --shot docs/checkpoints/<step>.png   # waits for streaming idle; then Read the PNG
./build/debug/town.exe --view top --lod-tint --shot out.png   # LOD rings from above (red 0, green 1, blue 2)
./build/debug/town.exe --frames 120                        # smoke run; GL errors abort (exit 3)
./build/release/town.exe --view car-rear --time 480 --shot out.png  # at night (day 0-420 s, night 420-540)
./build/debug/town.exe --no-menu                           # straight into the town (no start menu)
./build/debug/town.exe --view garden --play --shot out.png # third person (waits for the player to stand)
./build/debug/town.exe --view garden --play --act aim --shot out.png  # or --act run / drive
./build/release/town.exe --view streets --play --act watch --shot out.png  # traffic, camera at the view
./build/release/town.exe --view streets --play --act cockpit --shot out.png  # driving, first person (or roadside / side)
./build/release/town.exe --view crossing --play --act watch --shot out.png # pedestrians at a junction
./build/release/town.exe --view giver --play --act talk --shot out.png  # a mission giver's talk
./build/release/town.exe --view station --play --act train --shot out.png  # waits for a train (42 s), boards, rides 25 s
./build/release/town.exe --view pilot --play --act fly --shot out.png  # the base's fighter, 30 s into a climb (newsroof: the helicopter; fly-cockpit: first person)
./build/debug/town.exe --view garden --play --act eyes --shot out.png  # first person on foot
./build/release/town.exe --view streets --play --act map --shot out.png  # the in-game map
./build/release/town.exe --play --mission 34 --shot out.png  # a run under way, 12 m short of its first ring
./build/debug/town.exe --view people --lineup --shot out.png  # every person variant (people-close)
./build/debug/town.exe --seed 42 --map out.png             # writes three plan maps for the selected region, no window
./build/release/town.exe --seed 42 --street-benchmark --shot out.png  # live downtown benchmark
./build/release/town.exe --flyover --shot out.png          # perf: frame + GPU section stats (without --shot it never exits)
./build/debug/town.exe --view skyline --off mullions --shot out.png  # a feature off (shadows, mullions, interior, painted)
```
Named views are in `src/views.hpp` (zone views placed for seed 42). Controls: click to capture
the mouse (Esc frees it and opens the menu: `menu.hpp`) or hold RMB; WASD, Q/E down/up, Shift fast, Ctrl faster (x300; Ctrl+Shift x3000), wheel = speed,
Tab fly / third person (Space jump, Shift sprint, Ctrl walk, F draw / holster, 1–5 weapons and wheel to cycle on foot, right click aim on / off, left click fire, E car or plane in / out (a traffic car under 8 m/s too) or take a mission, 5-8 cameras (any vehicle; on foot 6 first person, the rest third), I flips an upset car, Backspace give it up, M the map, flying too), F5 reloads shaders and rebakes
sky, materials and impostors.

## Where things are
- **App:** `main.cpp` (loop), `app_window` (window, GL context), `daylight.hpp` (the day clock), `game.hpp` (`Game` per seed: world, people, play, missions, map), `hud.hpp` (compass, timer), `map_view.hpp` (the M map; its picture: `map_image`), `speaker` (SDL3 audio out), `sounds` (steers the mixer from the game), `options.hpp` (args), `menu.hpp`, `overlay.hpp` (FPS, crosshair), `loading.hpp` (UI font, the loading frame), `views.hpp`, `flyover.hpp`,
  `camera.hpp`.
- **Play (pure, Jolt):** `physics` (world, layers, static cell bodies, casts), `gen/colliders`,
  `player` (CharacterVirtual), `follow_camera`, `car_camera` (keys 5-8, every vehicle), `vehicle` (Jolt wheeled car), `cars` (parked
  bodies, driven cars), `play` (ties them together, collider streaming; `play_hits`: knocked over, shots), `ragdoll`, `crash` (crash kicks), `aircraft` (flight model, helicopter too) + `planes` (the airfields' planes and the news helicopter, flying; the station lift), `trains` (timetabled trains on the railway, boarding),
  `fences` (loose fence panels; `fence_draw.hpp`), `bushes` (soft, pushed aside; `bend.glsl`); `input` (keyboard).
- **Traffic (pure, Jolt):** `traffic/lanes` (lane graph), `traffic/driver` (route, steering, FSM),
  `traffic/traffic` (spawn, sense, junctions).
- **Pedestrians (pure):** `crowd/sidewalks` (walkway graph, `traffic::Lanes` form),
  `crowd/walker` (FSM), `crowd/crowd` (spawn, threats, animators, tinted draws).
- **Missions (pure):** `missions/mission` (model, run state machine), `missions/generate` (75 per seed), `missions/progress` (`missions.txt`), `missions/director` (the run in play, markers, blips), `missions/givers`, `missions/cup` (the trophy; drawn by `trophy_draw.hpp`).
- **Audio (pure):** `audio/mixer` (positioned voices, stereo), `audio/effects` (shots, engines, squeal, thumps, steps, clatter, train rumble), `audio/ambience` (wind, surf, birds, hum), `audio/babble` (a giver's gibberish voice), all synthesized.
- **Animation (pure):** `anim/rig` (poses, sampling, blending, skin matrices), `anim/animator`
  (locomotion FSM, aim layer, item); GL side `skinned` + `skin.glsl` (also draws moving cars,
  `vehicle_draw.hpp`).
- **People (pure):** `anim/human` (rig) + `human_clips`, `anim/human_mesh` (look, body) +
  `human_head` + `look` (outfits), `anim/skin_builder`; `people` (the variants, `--lineup`).
- **Plan (pure, one per active region):** `noise`, `terrain` (the island), `grid` (8 m tiles, 256 m cells),
  `neighbourhood`, `roads` + `streets` + `grade` (graded main roads), `plots`, `fields`, `tracks` (farm tracks), `wild` (farm belts, heath), `towns` (the other towns) + `route` (roads over land), `airfields`, `news` (the news station), `railway` (the loop, its grade, stations) + `terrain_cut` (cuttings), `plan` (ties them together, `--map`).
- **Streaming:** `world` (LOD choice, jobs on `workers`, uploads within a budget), `cell_meshes`
  (GPU side, LOD fades), `vertex_pack` (32 B GPU vertex, indexed meshes).
- **Cell generation (`src/gen/`, runs on workers):** `cell` (placements + `generateCell`), `news` (the station), `railway` (track, bridges, portals),
  `terrain_mesh`, `road_mesh` / `road_corner`, `field_mesh` (fields, farm tracks), `fence` / `yard` / `rural`, `city_ground` (paving, parks), `airfield`,
  `vegetation` / `forest` / `grass`.
- **Aircraft: `gen/aircraft` (models; solids from `gen/shapes`), trains: `gen/train`. Buildings (`src/gen/`):** `building` (types, params, dispatch, shared parts), one file per type
  (`office`, `highrise`, `victorian`, `barn`, `warehouse`, `shed`), `facade`, `windows*`;
  geometry via `mesh.hpp` (`MeshBuilder`). Plants: `plants`, `plant_parts`, `tree`, `bush`.
  Cars: `car` (models) + `car_body` (the lofted body), `parking` (slots per cell).
- **Renderer:** `renderer` (passes, culling, stats; `renderer_actors`: people, moving cars; `renderer_shadows`), `markers` (mission beacons and rings), `gl` (RAII, debug callback), `shader_src`
  (`#include`), `shadow`, `sky` + `sh`, `materials` + `material_id`, `instancing`, `impostors`,
  `ocean`, `far_mask` (where the cells cut the far ground), `cloud_pass` (half-size clouds), `particle_pass` (smoke and fire from `fx/particles`, pure), `cull`, `gpu_timer`. `scene.hpp`: the vertex format, quads, boxes.
- **Shaders:** `pbr.*` (+ `pbr_solid.frag`: plants with early depth tests, `pbr_depth.frag`: the cut-out pre-pass) + `common.glsl` (sun, sky, fog; tune + F5), `clouds` (+ `clouds.frag`: the cloud march, `cloud_up.frag`: its composite), `noise`, `terrain`,
  `daylight` (the night dim), `window`, `foliage`, `fence`, `impostor`, `lod_fade`, `paving`, `asphalt`, `sign` (plates, signs) (.glsl), `ocean.*`, `marker.*`, `particle.*`, `shadow.*`, `sky.frag`,
  `bake_*.frag` (`bake_leaves`: foliage patterns, `Materials::leaves`), `tonemap.frag`.
- **Tests:** `tests/test_<area>.cpp`; `mesh_checks.hpp` checks meshes are valid / closed / outward.

## Gotchas
- `shadow::kSunDir` = `kSunDir` in `common.glsl`.
- `enum class Material` order = layers in `bake_material.frag`.
- Shader errors print `[source i=file]`; NVIDIA reports `i(line)`.
- ./README.md is just for github purposes.
- `sed -i` (Git Bash) silently rewrites CRLF files as LF, and `\r$` patterns don't match:
  script edits in python (read, `\r\n` -> `\n`, edit, write back with `\r\n`). Check with
  `git ls-files --eol | grep w/lf`.
