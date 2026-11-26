// Fair-weather cumulus in a thin layer (stage 10). Needs common.glsl first; the coverage map is
// baked by bake_clouds.frag and drifts with the wind. Included with #include "clouds.glsl".

const float kCloudBase = 1200.0;   // metres
const float kCloudTop = 1600.0;    // the tallest domes reach this
const float kCloudTile = 12000.0;  // metres per repeat of the coverage map
const vec2 kCloudWind = vec2(7.0, 2.5);  // m/s

layout(binding = 8) uniform sampler2D uCloudMap;

// Coverage in [0, 1] above world xz at `seconds` on the cloud clock.
float cloudCoverage(vec2 worldXZ, float seconds) {
    return texture(uCloudMap, (worldXZ - kCloudWind * seconds) / kCloudTile).r;
}
