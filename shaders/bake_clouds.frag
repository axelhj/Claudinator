#version 460 core
// Bakes the cloud coverage map (src/sky.cpp): one tile of kCloudTile metres (clouds.glsl) that
// repeats seamlessly. r = coverage in [0, 1]: 0 is clear sky, higher is a thicker, taller cloud.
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
    // Fair-weather cumulus: blobs of a few hundred metres, sparser or denser by region.
    float region = fbm(uv, 3, 10, 2);
    float n = fbm(uv, 24, 20, 5);
    float threshold = mix(0.62, 0.5, smoothstep(0.35, 0.65, region));
    float coverage = clamp((n - threshold) / 0.22, 0.0, 1.0);
    oCoverage = vec4(coverage, 0.0, 0.0, 1.0);
}
