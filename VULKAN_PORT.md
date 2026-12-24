# Vulkan renderer

The renderer defaults to the drawable's native pixel size. Use `--render-scale 60`
to render the scene at 60% of each drawable dimension, then upscale it before
drawing the native-resolution HUD and menus. The option accepts 25–100%. `--short-draw-distance`
brings cell and vegetation LOD transitions closer and shortens the outer shadow
cascade. Both modes use the same material shading, glass, cloud and shadow
passes. Far terrain continues to cover the horizon. During live play, sustained
frame times above 20 ms reduce the active draw-distance budget by 30% per step,
with a floor of 30% of normal. Recovery waits for several seconds of headroom.

Use a Release build to measure frame times. The downtown benchmark warms
streaming, then measures a moving camera with live cars and pedestrians.

```sh
cmake --preset release -DTOWN_GPU_TESTS=ON
cmake --build --preset release
./build/release/town --seed 42 --street-benchmark
./build/release/town --seed 42 --street-benchmark --short-draw-distance
ctest --test-dir build/release -L gpu --output-on-failure
```

On Windows use `build/release/town.exe`. The GPU tests need access to the
desktop window system. Benchmark output includes the drawable and scene
sizes, frame time, CPU update and recording, presentation and waits, and
GPU pass timings.
