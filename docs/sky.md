# Sky and clouds

## How it works
- **Sky after the scene:** the sky pass fills only the pixels left at far depth (GEQUAL).
- **Clouds are a layer in the world** (1.2–2.1 km up), from a baked tiling coverage map that
  holds darkness and height. There are small low puffs and big towering clouds, some of them
  grey.
- **Their own pass:**
  - It runs over everything, after the sea.
  - Each ray is clipped to the layer and to the opaque depth, so the camera flies into and
    over them.
  - Nothing built reaches the cloud base, so the sea needs no depth of its own.
- **The march:**
  - Big steps through clear air.
  - Short steps (30 m, longer with distance) once inside a cloud, so the per-pixel jitter
    shows no coarse grain up close.
- **Half resolution** (`cloud_pass`):
  - The march writes colour and a depth limit at half size.
  - `cloud_up.frag` composites, weighting the four texels round a pixel by their depth, so
    edges stay sharp at buildings.
  - This costs about a third: inside a cloud 1.6 ms, from the ground 0.6 ms.
- **Far plane:** it grows with height (`Camera::far`, up to 50 km).
- **Cloud shadows** on the ground. **Env cubemap:** re-rendered every 0.5 s from the camera
  (the clouds move), with SH only on F5.
- **Shots** freeze the cloud clock.

## History
- **10:** baked coverage, the cumulus slab in the sky pass, shadows, the cubemap.
- **23:** clouds in the world, in their own pass.
- **25:** short steps inside clouds.
- **29:** half resolution (the user chose this option).
