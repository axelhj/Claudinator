# town — procedural coastal town (C++20 / OpenGL 4.6, no engine)

Plan & step list: `docs/ROADMAP.md` (read it first; it says which files each step touches).

## Rules
- Never read `third_party/` or `build/` (incl. `build/*/_deps/`). They're generated/vendored.
- Files stay under 400 lines. Pure generators (no GL) for all procedural code.
- Zero warnings: our target builds with `-Wall -Wextra -Werror`.
- Commit after each step; tag `stage-N` at stage end.

## Commands (Git Bash; toolchain is MSYS2 Clang 21 + Ninja in `C:\msys64\mingw64\bin`)
```
cmake --preset debug   && cmake --build --preset debug     # build/debug/town.exe
cmake --preset release && cmake --build --preset release   # build/release/town.exe
```
```
ctest --preset debug                                       # doctest unit tests (town_tests.exe)
./build/debug/town.exe --seed 42 --view default --shot docs/checkpoints/<step>.png   # then Read the PNG
./build/debug/town.exe --frames 120                        # smoke run; GL errors abort (exit 3)
```
Controls: left-click scene = capture mouse to look (Esc frees, Esc again quits) or hold RMB;
WASD, Q/E down/up, Shift fast, wheel = fly speed, Tab fly/walk, F5 reload shaders.

## File map
- `CMakeLists.txt` — fetches SDL3 3.2.30, GLM 1.0.3, ImGui 1.92.9; vendored glad/stb/doctest; `townlib` (pure code, tested), `town` exe, `town_tests`. `town_options()` = -Werror + Debug UBSan trap + `_GLIBCXX_ASSERTIONS`. Shader dir is baked in as `TOWN_SHADER_DIR` (source tree, for hot reload).
- `CMakePresets.json` — debug/release configure, build and test presets (clang, Ninja)
- `third_party/` — glad2 2.0.8 (GL 4.6 core), stb_image_write 1.19, doctest 2.5.2
- `src/main.cpp` — args (`--seed --view --shot --frames`), named views `kViews` (default, closeup), window/context (debug flag in Debug only), input, overlay, loop, Optimus export
- `src/gl.hpp/.cpp` — RAII handles (`gl::Buffer/VertexArray/Program/Texture/Framebuffer`), debug callback (aborts on errors, mutes known NVIDIA noise), `compileProgram`, `saveScreenshot`
- `src/shader_src.hpp/.cpp` — `#include` expansion with `#line` markers (pure). Errors print `[source i=file]`; NVIDIA reports `i(line)`
- `src/camera.hpp` — fly/walk camera (pure), `groundHeight()` stub (→ grid.hpp in 2a)
- `src/shadow.hpp` — sun shadow cascades (pure): 2 cascades split at 30/180 m, sphere-fit + texel-snapped
  ortho, 2048² each. `shadow::kSunDir` must match `kSunDir` in `common.glsl`
- `src/renderer.hpp/.cpp` — shadow pass (depth array, one FBO per layer) → 4× MSAA RGBA16F target:
  sky pass → PBR geometry → tonemap to window.
  Test scene: 8 m cube, 2 m box, roughness/metal sphere rows, fog marker pillars to 3 km, 12 km ground
- `shaders/` — `common.glsl` (sun, sky/ambient/fog functions, exposure; tune + F5),
  `pbr.vert/.frag` (GGX + Lambert, 3×3 bilinear PCF with normal offset + cascade blend,
  hemisphere ambient, height fog), `shadow.vert/.frag` (depth only), `fullscreen.vert`,
  `sky.frag` (gradient placeholder until 1c), `tonemap.frag` (per-sample ACES, sRGB, dither)
- `tests/` — `test_main.cpp` (doctest main), `test_camera.cpp`, `test_shader_src.cpp`, `test_shadow.cpp`
