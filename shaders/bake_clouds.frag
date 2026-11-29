#version 460 core
// Bakes the cloud coverage map (src/sky.cpp): one tile of kCloudTile metres (clouds.glsl) that
// repeats seamlessly. r = coverage in [0, 1]: 0 is clear sky, higher is a thicker, taller cloud;
// g = darkness in [0, 1] (grey, denser clouds); b = height in [0, 1] of the layer the clouds here
// reach at full coverage.
#include "noise.glsl"

in vec2 vNdc;

out vec4 oCoverage;

// `octaves` octaves of periodic value noise, coarsest `cells` across the tile.
float fbm(vec2 uv, int cells, int salt, int octaves) {
    float sum = 0.0, amp = 0.5, norm = 0.0;
    for (int o = 0; o < octaves; ++o, cells *= 2, amp *= 0.5) {
        sum += amp * periodicNoise(uv * float(cells), ivec2(cells), salt + o);
        norm += amp;
    }
    return sum / norm;
}

void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    // Cumulus: small puffs of a few hundred metres in some regions, big towering clouds of a
    // kilometre or two in others; sparser or denser by region.
    float region = fbm(uv, 3, 10, 2);
    float big = smoothstep(0.32, 0.6, fbm(uv, 4, 40, 2));
    float n = mix(fbm(uv, 16, 20, 5), fbm(uv, 5, 30, 5), big);  // (larger, wider clouds)
    float threshold = mix(0.6, 0.46, smoothstep(0.35, 0.65, region));
    float coverage = clamp((n - threshold) / mix(0.2, 0.26, big), 0.0, 1.0);
    // Small puffs stay low, big clouds tower.
    float height = mix(0.4, 1.0, big);
    // Darker where a slow field says so, and in the big clouds.
    float dark = smoothstep(0.45, 0.75, fbm(uv, 5, 50, 3)) * mix(0.35, 1.0, big);
    oCoverage = vec4(coverage, dark, height, 1.0);
}
