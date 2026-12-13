# Numerical precision at distant map locations

This is a source review, not a measured failure report. Coordinate handling is unchanged by this work.

## Existing protections

RegionFrame stores catalogue origins and local/world conversion in doubles (src/regions.hpp). Catalogue origins are about 90–114 million metres from home. Active-region terrain/planning coordinates are local rather than catalogue coordinates. Camera retains a double position behind its published float position (src/camera.hpp). Mesh vertices are local floats, and Renderer subtracts mesh and render origins in doubles before casting the small difference to float (src/renderer.cpp). Reversed depth improves depth precision; it does not restore precision already lost in vertex coordinates.

Jolt is configured with DOUBLE_PRECISION ON (CMakeLists.txt). Physics body translations use RVec3 and double world positions; shapes and velocities remain floats (src/physics.hpp, src/physics.cpp). This protects absolute body placement but not every query input.

## Float spacing

IEEE binary32 spacing within each magnitude band is 2^(floor(log2(abs(x)))-23) metres. These are representable step sizes, not guaranteed error bounds for chains of arithmetic.

| Coordinate magnitude | Float spacing | Double spacing, approximately |
|---|---:|---:|
| 256 m cell-local | 0.0000305 m | 5.68e-14 m |
| 65,536 m | 0.0078125 m | 1.46e-11 m |
| 524,288 m | 0.0625 m | 1.16e-10 m |
| 4,194,304 m | 0.5 m | 9.31e-10 m |
| 67,108,864 m | 8 m | 1.49e-8 m |
| 134,217,728 m | 16 m | 2.98e-8 m |

## Potential problems

- Camera.pos is a float mirror. precisePosition preserves the double value only while that mirror equals the published value. Callers that change the float mirror directly may reset the precise position to an already rounded value. At a distant active-region edge this could produce centimetre-to-metre steps even though normal camera movement uses doubles.
- Renderer sends uRenderOrigin as two floats and shaders reconstruct world xz by adding that origin to camera-relative positions. Fine procedural textures, terrain classification, cloud shadows and coverage lookup can lose local detail or move in steps far from the active-region origin. Subtracting the origin correctly for geometry does not protect reconstructed absolute shader coordinates.
- Physics World::castRay accepts a float origin, then converts it to double. Precision lost by the caller is unrecoverable. Other casts accept doubles. Inspect callers and contact stability at distant local sites before claiming all interactions are precise.
- Large collision or render meshes retain float vertices. Cell-local meshes have good resolution; broad far tiles and any unusually long locally authored geometry have larger float steps. Thin roof details, nearly coplanar surfaces and road decals can flicker before broad terrain shows visible error.
- Shadow fitting, transforms and the GPU view-projection matrices use floats. Large relative distances and thin overlapping silhouettes can cause unstable shadow edges even with accurate camera/body placement.
- Grid indices use signed integers. At 8 m per tile, signed 32-bit tile conversion reaches its representable range around 17.18 billion metres per axis. This is beyond present catalogue origins, but feeding unbounded travel coordinates into tileAt would eventually be unsafe. Road junction keys quantized to decimetres have a lower signed-32-bit limit near 214.75 million metres if supplied absolute coordinates. Active-region local usage is currently much smaller.
- Region transitions rely on subtracting catalogue origins before local float conversions. Accidentally supplying catalogue positions to local planning, physics or shaders would expose 8–16 m float spacing around the most distant regions. Double conversion round trips themselves are much more precise.

## Suggested future verification

Compare identical local poses at the home origin, near 500 km, near a remote region edge, and after travel to a distant catalogue region. Record sub-centimetre camera motion, thin roof/decal stability, grass and tree texture motion, vehicle/contact jitter, ray hits, shadows and region round trips. Test positive and negative axes. These are proposed checks; this report changes no precision behavior and does not claim those failures have been reproduced.
