# town — procedural coastal town (C++20 / OpenGL 4.6, no engine)

Read [the docs index](docs/INDEX.md) if the documentation export is present.
The external management tool holds the plans and reference material. Use the plan the
user identifies for the task. If a necessary plan or reference is missing, ask for
that item. See [the source index](#where-things-are) for implementation pointers.

## Rules
- Never read `third_party/` or `build/` (incl. `build/*/_deps/`): vendored / generated.
- Files stay under 400 lines. Procedural code is pure (no GL) and unit-tested.
- Zero warnings (`-Wall -Wextra -Werror`); Debug adds UBSan trap + `_GLIBCXX_ASSERTIONS`.
- Randomness only via `rng::hash` / `Rng` (`src/rng.hpp`), never std distributions (not portable).
- Files are UTF-8 with CRLF line endings; keep both when editing.
- Give a full summary before handing the turn back whenever work wraps up or stops.
  Cover completed changes, verification, and anything outstanding. An interruption is
  an exception. When resuming after an interruption, briefly say where work left off.
- Make one commit per each or every few completed numbered steps or lettered substeps.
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
- The user playtests the game and records changes worth making as follow-up plans.
  Once the user gives the go-ahead, implement the plan, run the relevant tests and
  smoke runs, and inspect captures where useful. Report what you verified and what
  still needs a playtest. Ask for input when a decision blocks the plan.

## Commands (Git Bash; MSYS2 Clang 21 + Ninja in `C:\msys64\mingw64\bin`)
```
cmake --preset debug   && cmake --build --preset debug     # build/debug/town.exe
cmake --preset release && cmake --build --preset release   # build/release/town.exe
ctest --preset debug                                       # doctest (town_tests.exe)
./build/debug/town.exe --view top --lod-tint --shot out.png   # LOD rings from above (red 0, green 1, blue 2)
./build/debug/town.exe --frames 120                        # smoke run; fatal OpenGL debug messages abort the process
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
Tab fly / third person (Space jump, Shift sprint, Ctrl walk, F draw / holster, 1–5 weapons and wheel to cycle on foot, right click aim on / off, left click fire, E car or plane in / out (a traffic car under 8 m/s too) or take a mission, 5-8 cameras (any vehicle; on foot 6 first person, the rest third), I resets night to morning or flips an overturned car, Backspace give it up, M the map, flying too), F5 reloads shaders and rebakes
sky, materials and impostors.

## Where things are
- **App:** `main.cpp` (loop), `app_window` (SDL window and OpenGL context),
  `game_session.hpp` (startup and region transitions), `daylight.hpp` (the day clock), `game.hpp` (`Game` per seed: world, people, play, missions, map), `hud.hpp` (compass, timer), `map_view.hpp` (the M map), `map_image` (map generation), `map_tiles.hpp` (expanded map tiles), `speaker` (SDL3 audio out), `sounds` (steers the mixer from the game), `options.hpp` (args), `boot_menu.hpp` (startup menu), `menu.hpp` (pause menu), `overlay.hpp` (FPS, crosshair), `loading.hpp` (UI font, the loading frame), `views.hpp`, `flyover.hpp`,
  `camera.hpp`.
- **Play (pure, Jolt):** `physics` (world, layers, static cell bodies, casts), `gen/colliders`,
  `player` (CharacterVirtual), `follow_camera`, `car_camera` (vehicle views), `vehicle` (Jolt wheeled car), `cars` (parked
  bodies, driven cars), `play` (player simulation and collider streaming), `play_hits`, `play_health`,
  `play_weapons`, `play_interior`, `play_board`, `ragdoll`, `crash` (crash kicks), `aircraft` (flight model, helicopter too) + `planes` (the airfields' planes and the news helicopter, flying; the station lift), `trains` (timetabled trains), `boats`, `boat_physics`, `shipping` (boat traffic),
  `fences` (loose fence panels; `fence_draw.hpp`), `bushes` (soft, pushed aside; `bend.glsl`); `input` (keyboard).
- **Traffic (pure, Jolt):** `traffic/lanes` (lane graph), `traffic/driver` (route, steering, FSM),
  `traffic/traffic` (spawn, sense, junctions).
- **Pedestrians (pure):** `crowd/sidewalks` (walkway graph, `traffic::Lanes` form),
  `crowd/walker` (FSM), `crowd/crowd` (spawn, threats, animators, tinted draws).
- **Missions (pure):** `missions/mission` (model, run state machine), `missions/generate` (75 per seed), `missions/progress` (saved progress, with the `missions.txt` path in `game.hpp`), `missions/director` (the run in play, markers, blips), `missions/givers`, `missions/cup` (the trophy; drawn by `trophy_draw.hpp`).
- **Audio (pure):** `audio/mixer` (positioned voices, stereo), `audio/effects` (shots, engines, squeal, thumps, steps, clatter, train rumble), `audio/ambience` (wind, surf, birds, hum), `audio/babble` (a giver's gibberish voice), all synthesized.
- **Animation (pure):** `anim/rig` (poses, sampling, blending, skin matrices), `anim/animator`
  (locomotion FSM, aim layer, item). Rendering uses `skinned` and `skin.glsl`. Vehicle draw data is
  in `vehicle_draw.hpp` and rendered by `renderer_actors.cpp`.
- **People (pure):** `anim/human` (rig) + `human_clips`, `anim/human_mesh` (look, body) +
  `anim/human_head`, `anim/human_hair`, and `anim/look` (outfits), `anim/skin_builder`; `people` (the variants, `--lineup`).
- **Plan (pure, one per active region):** `noise`, `terrain` (the island), `grid` (8 m tiles, 256 m cells),
  `neighbourhood`, `roads` + `streets` + `grade` (graded main roads), `plots`, `fields`, `tracks` (farm tracks), `wild` (farm belts, heath), `towns` (the other towns) + `route` (roads over land), `airfields`, `news` (the news station), `railway` (the loop, its grade, stations) + `terrain_cut` (cuttings), `harbour` (ports), `metro` and `layout` (urban layout), `plan` (regional generation).
- **Streaming:** `world` (LOD selection and streaming), `workers` (worker pool),
  `world_content` (generated cell and far content), `world_far` (far terrain meshes),
  `cell_meshes` (GPU uploads and LOD fades), `vertex_pack` (32 B GPU vertex, indexed meshes).
- **Cell generation (`src/gen/`, runs on workers):** `cell` (placements + `generateCell`), `news` (the station), `railway` (track, bridges, portals),
  `terrain_mesh`, `road_mesh` / `road_corner`, `field_mesh` (fields, farm tracks), `fence` / `yard` / `rural`, `city_ground` (paving, parks), `airfield`,
  `vegetation` / `forest` / `grass`.
- **Models (`src/gen/`):** `aircraft`, `boat`, `train`, `car` and `car_body`.
  Building types dispatch through `building`. Shared building details live in `facade`,
  `windows`, `windows_compound`, `interior`, and `interior_layout`. Plant geometry lives in
  `plants`, `plant_parts`, `tree`, and `bush`. Shared geometry helpers live in
  `src/mesh.hpp` and `src/gen/shapes.hpp`.
- **Renderer:** `renderer` (passes, culling, stats; `renderer_actors` for moving objects, `renderer_shadows`, `renderer_far`, `renderer_alpha`), `markers` (mission beacons and rings), `gl` (RAII, debug callback), `shader_src`
  (`#include`), `shadow`, `sky` + `sh`, `materials` + `material_id`, `instancing`, `impostors`,
  `ocean`, `far_mask` (where the cells cut the far ground), `cloud_pass` (half-size clouds), `particle_pass` (smoke and fire from `fx/particles`, pure), `cull`, `gpu_timer`. `scene.hpp` defines source vertices and basic geometry.
- **Shaders:** `pbr.vert` and `pbr.glsl` (shared PBR implementation used by
  `pbr.frag`, `pbr_solid.frag` for early depth tests, and `pbr_depth.frag` for the cut-out pre-pass) + `common.glsl` (sun, sky, fog; tune + F5), `clouds` (+ `clouds.frag`: the cloud march, `cloud_up.frag`: its composite), `noise`, `terrain`,
  `daylight` (the night dim), `window`, `foliage`, `fence`, `impostor`, `lod_fade`, `paving`, `asphalt`, `sign` (plates, signs) (.glsl), `ocean.*`, `marker.*`, `particle.*`, `shadow.*`, `sky.frag`,
  `bake_*.frag` (`bake_leaves.frag` creates foliage patterns), `tonemap.frag`,
  and `draw.glsl` (shared draw parameters for OpenGL and Vulkan shader builds).
- **Tests:** [test guide](tests/README.md), `tests/test_<area>.cpp` for unit tests,
  `tests/mesh_checks.hpp` for geometry assertions, and `tests/render_transitions.cpp` for the optional GPU test.

## Gotchas
- `shadow::kSunDir` = `kSunDir` in `common.glsl`.
- `enum class Material` order = layers in `bake_material.frag`.
- Shader errors print `[source i=file]`; NVIDIA reports `i(line)`.
- ./README.md is just for github purposes.
- `sed -i` (Git Bash) silently rewrites CRLF files as LF, and `\r$` patterns don't match:
  script edits in python (read, `\r\n` -> `\n`, edit, write back with `\r\n`). Check with
  `git ls-files --eol | grep w/lf`.
