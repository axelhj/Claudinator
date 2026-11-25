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
Tests (`ctest --preset debug`) and `town.exe --seed N --view NAME --shot out.png` arrive in step 0c.

## File map
- `CMakeLists.txt` — fetches SDL3 3.2.30 + GLM 1.0.3, builds vendored glad, `town` exe (static link, Debug = UBSan trap + `_GLIBCXX_ASSERTIONS`)
- `CMakePresets.json` — debug/release presets (clang, Ninja)
- `third_party/glad/` — glad2 2.0.8, GL 4.6 core, no extensions
- `src/main.cpp` — window, GL 4.6 core debug context, main loop
