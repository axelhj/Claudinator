#version 460 core
#include "draw.glsl"
                                                                                               
                                                                                                 
                                                                                                  
                                                                                                 
#include "noise.glsl"

layout(location = 0) in vec2 vNdc;

layout(location = 0) out vec4 oCoverage;

                                                                               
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
                                                                                             
                                                               
    float region = fbm(uv, 3, 10, 2);
    float big = smoothstep(0.36, 0.67, fbm(uv, 5, 40, 2));
    // Warp the coverage once at bake time. The same periodic field shapes
    // the cloud silhouette, its distant approximation and its shadow.
    vec2 flow = vec2(fbm(uv, 17, 100, 2), fbm(uv, 17, 110, 2));
    vec2 bank = uv + .019 * (flow - .5);
    float n = mix(fbm(bank, 22, 20, 4), fbm(bank, 9, 30, 4), big);
    n += .072 * (fbm(uv, 52, 120, 2) - .5);
    float open = smoothstep(0.30, 0.66, region);
    float threshold = mix(0.68, 0.45, open);
    float coverage = clamp((n - threshold) / mix(0.20, 0.26, big), 0.0, 1.0);
    float height = mix(0.29, 1.0, big) * mix(0.78, 1.0, open);
    float dark = smoothstep(0.44, 0.72, fbm(uv, 8, 50, 3)) * mix(0.24, 0.85, big);
    // Warp the small-scale erosion field before baking it. Both inputs
    // wrap across the texture edges, including when a front crosses a seam.
    vec2 eddy = vec2(fbm(uv, 4, 80, 3), fbm(uv, 4, 90, 3));
    float detail = fbm(uv + .095 * (eddy - .5), 6, 70, 5);
    oCoverage = vec4(coverage, dark, height, detail);
}
