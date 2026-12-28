# Battle

Watch an autonomous battle on a dark, 500 km wide map. Each side fields 500 people in 25 groups and starts with $1,000,000 before purchases. Red enters from the west while Blue prepares its territory. Some seeds have a dry valley. Others have a river with three bridges.

## Build and run

Use CMake 3.28+, Ninja, a C++20 Clang or GCC toolchain and Lua development files (LuaJIT 2.1 or Lua 5.1+). By default the build can use SDL3, doctest and the font header from the `third_party/` directory at the repository root.

```sh
cmake --preset debug
cmake --build --preset debug
./build/debug/battle
```

Omit `--seed` for a random battle each time. The header and terminal show the seed. Pass that number with `--seed` to replay the same map and battle. Try `--seed 45` for a dry valley or `--seed 42` for a river with three bridges.

For another dependency directory, configure with `cmake --preset debug -DBATTLE_DEPS=/path/to/third_party`. The expected paths are `SDL/CMakeLists.txt`, `doctest/doctest.h` and `imgui/imstb_truetype.h`. Installed SDL3 3.2+, doctest and stb_truetype packages also work. Keep the source tree available at runtime. The host reads `lua/` directly on launch.

## Observe a match

The dashed outlines show each territory’s original 75 km radius. Tint shows ownership. Hatching marks contested cells. Thirty uninterrupted simulated minutes of unopposed presence transfer a cell. Groups cannot claim land across a river. The sidebar reports how much of each side's home territory it still holds.

| Input | Effect |
| --- | --- |
| Wheel | Zoom at the cursor from 1× to 960× |
| Drag or arrows | Pan the map |
| 0 | Reset the view |
| Hover, click | Inspect a group or soldier, pin its report or clear the pin |
| Space | Pause or resume |
| 1, 2, 3, 4 | Real time, 60×, Auto (default, up to 300×), 1,200× |
| Hold Tab | Run quiet turns at 6,000×. Shots and drone missions use the selected speed. |
| F | Follow the pinned group, soldier, drone or plane. Panning releases the camera. |
| M | Mute or unmute effects |
| N | Pick a new random map, or advance to the next seed when launched with `--seed` |
| Esc | Quit |

Each side has two six-person special operations teams. Infantry has four groups of 23 and eight of 22. All other groups start with 20.

The live viewer caps drawing at 30 fps. A quiet 1× overview redraws once per second below 3× zoom and six times per second below 16×. Input wakes it immediately. Close views, effects and flights use the full cap. Paused and completed battles wait for input or window events. Offline `--frames` captures still sample at 60 Hz without waiting.

At high speeds, a frame can span several turns. The simulation resolves and validates every turn. Playback keeps sound cues and motion history from intervening turns and builds a full display snapshot only for the turn on screen.

All living troops vote on **one shared turn**. Movement and combat take 1–60 simulated seconds per turn. When everyone is waiting and temperature is zero, a turn can last up to ten minutes. A single patrol or march restores the one-minute cap. The lower-right chart plots duration in cyan and temperature in gold. Temperature runs from 0 to 100 and rises with urgent requests, shots and impacts. Auto slows down for short turns and visible effects.

New contacts are discovered only when a turn ends. The lines between positions are for playback. Headquarters flags mark each side’s command post. Confirmed reports age out after 30 simulated minutes. Rings indicate recent activity, and busy crossings influence routes and guard assignments.

Pin a group below 16× zoom to see its side’s opening intelligence. A rectangle covers one eighth of the battlefield. Gold circles mark estimated positions. Hover near a circle to inspect its confidence and uncertainty. The strongest lead guides movement when no sightings or recent activity are available. Estimates cannot authorize attacks. Confidence declines over 12 simulated hours for groups and 48 hours for command posts, works and airbases.

Gold contours show elevation at 60 m intervals, with finer 30 m lines at 3× zoom. Ridges obstruct ground sight lines. Slopes affect walking speed. Green shading shows woods. With a clear sight line, ground units can detect exposed groups within 6 km. Unexposed troops in woods, ditches and prepared positions can stay concealed beyond 850 m. Special ops can hide beyond 450 m even on open ground. Inspect a group to see its visibility and supply status. Individual tree crowns appear once they span at least three pixels. Rivers can run through either side of the map, far from the opening front.

Group symbols appear where individual markers would overlap. Badges stay at the group’s location, even in a crowd. Hover to bring the closest badge to the front. The white bar shows group strength.

Zoom in to see soldiers at their simulated positions. A short line shows facing and a ring indicates shelter or concealment. Click a soldier and press **F** to keep them in view while inspecting their action, speed, fatigue, stress, initiative, turn request and group inventory.

Each soldier responds to group orders using a personal pace, fatigue, caution, terrain and exposure to incoming fire. Members can rest, patrol, take cover, regroup or cross a bridge independently. A group shares its equipment, objective and firing orders. The viewer plans one turn ahead to smooth movement across turn boundaries. Soldiers follow straight segments near crossings and fences.

A truck counter has a cab and wheels. Trucks assemble before advancing together. A lone operational truck can escort infantry. Pin a truck to see the column’s objective in gold. Its actual route follows roads, bridges and terrain. Zoom in to see the occupants and heading. Trucks can travel at 54 km/h along roads and 19.8 km/h on open ground.

Infantry within 100 m of an enemy truck can detect it by sight or movement. They can fire with a clear view, approach or radio a nearby group. A threatened driver usually tries to escape. An incapacitated driver cannot drive.

An antenna marks the drone crew on the ground. Fixed-wing crews use satellite guidance and aim to stay 30–50 km behind the leading infantry. They can launch at reports up to 75 km away and fly up to 90 km. Quadcopter crews have a 24 km launch range and 42 km of flight endurance. After ten simulated minutes of preparation, an unmanned quadcopter or fixed-wing drone takes off. Pin the crew or the gold aircraft to see the current aim point, countdown and guidance source. Press **F** on the aircraft to follow it until the mission ends. At each turn boundary a new sighting can change the aim point. Without contact, the drone continues to the last sighting. A red ring means the enemy spotted it and can try to shoot it down.

Each side starts with one fixed-wing aircraft at a runway. Click either the runway or the plane to inspect the mission and operating costs. Press **F** to follow the aircraft through takeoff, a single pass and landing. Its 20 ground staff stay at the base.

Only a current infantry, special operations or drone sighting can launch a sortie. The pilot needs a fresh report in range to release the payload. Without one, the plane returns with its payload. The budget covers round-trip fuel and new payloads. Landing starts seven hours of ground service. An aircraft shot down by air defense is lost for the rest of the battle.

The sidebar counts hits and attempts across both sides. A group rifle volley counts once even when several soldiers fire. Drone attempts include interceptions. The Red and Blue columns count surviving groups. The field log reports rifle volleys, mortar hits, drone activity and airstrikes.

Both sides pay for equipment, construction, operations and supplies from a single budget. Every ten simulated minutes, Red pays $365 plus $0.58 per remaining person and Blue pays $65 plus $0.40 per person. Friendly cells supply troops locally. Red also has a western staging area during deployment. Displacement and bankruptcy cut off supplies everywhere. Isolated groups can still fight using carried ammunition. They replenish when they regain supply access.

Without local supplies, fatigue builds even when resting. Regular personnel carry 22–26 hours of reserves and special ops carry 44–52 hours. With reserves gone, fully fatigued personnel succumb to exhaustion. The group inspector shows time until the first remaining member runs out. Select a soldier to see their individual time. Only elimination ends a battle. Simultaneous elimination is a draw.

## Repeat a run

```sh
./build/debug/battle --headless --seed 42
./build/debug/battle --seed 42 --turn 314 --zoom 1 --frames 28 --shot build/map.bmp
./build/debug/battle --seed 42 --turn 1929
luajit tools/scenes.lua 42
```

Seeds range from 1 to 2147483646. The second command captures the first truck engagement after 28 frames at 60 Hz. On a machine without a display, prefix it with `SDL_VIDEO_DRIVER=dummy SDL_RENDER_DRIVER=software`. The third opens the viewer just before the first aircraft takes off on an infantry report. The last prints replay commands for the first occurrence of each event in the current simulation. When present, `takeoff_drone` indicates a drone report. Look for `plane` for a strike or `drone` for a drone launch.

To inspect a full run, generate a standalone report and open the HTML file in a browser. Select a turn with the slider, zoom into 120 turns or jump to peak activity. The CSV download includes the shared duration, temperature, mean requests for Red and Blue, vote counts and the deciding rule.

```sh
luajit tools/turns.lua 42 > build/turns-42.html
```

The C++ build generates five 48 kHz mono WAVs beside the executable. Impact, rifle, launch, rotor and flyby effects can overlap. Use `--sound /path/to/impact.wav` to replace the impact effect (up to 16 MiB).

## Verify changes

```sh
ctest --preset debug-fast
ctest --preset debug-full
cmake --preset release && cmake --build --preset release
ctest --preset release
luajit tools/balance.lua 500
```

Debug enables UBSan for the native host and tests. Fast checks cover Lua rules, map placement, playback, drawing and the camera. Full checks add 100 complete matches and an SDL smoke run.

With these rules, seeds 1–500 produced 146 Red wins (29.2%), 354 Blue wins and no draws. All 500 battles ended by elimination and averaged 136.9 simulated hours.

The LuaJIT run reports turn duration, temperature, weapon hits and attempts, aircraft sorties, losses and spending, and outcomes by river type, victory condition and bankruptcy for seeds 1 through 500.

## Changing aircraft behavior

Start with `lua/aircraft.lua`. Its opening table sets speed, turning radius, release range, costs, budget reserves, service time and interception probability. The same module plans sorties and evaluates flight positions for both simulation and playback. Run `LUA_PATH='./lua/?.lua;;' luajit tests/aircraft.lua` for a focused check without a build or SDL window.

## Measure CPU time

Run `luajit tools/benchmark.lua 42` from the project root. An optional second argument selects another Lua source directory for comparison. The benchmark times a complete headless match, Auto and Tab + Auto at a fixed 30 frames per second of playback. It checks that all three runs agree on the outcome, turn count, elapsed battle time, damage, personnel and budgets.

The final measurements cover Lua drawing time and primitive counts at three zoom levels with a fixed camera after 37 completed turns. They assume cached terrain and exclude SDL, GPU work and frame pacing. Compare runs with the same seed and similar system load.
