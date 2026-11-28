#version 460 core
// Averages the half-size cloud march (src/cloud_pass.hpp) over 3x3 texels with binomial
// weights, each counted by how near its march limit is to this texel's: the per-pixel step
// jitter turns smooth, while clouds keep to building and hill edges.

layout(binding = 10) uniform sampler2D uClouds;  // rgb light, a transmittance
layout(binding = 11) uniform sampler2D uLimit;   // march limit (m)

out vec4 oColor;

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy), top = textureSize(uClouds, 0) - 1;
    float limit = texelFetch(uLimit, p, 0).r;
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            ivec2 c = clamp(p + ivec2(i, j), ivec2(0), top);
            float t = texelFetch(uLimit, c, 0).r;
            float w = float((2 - abs(i)) * (2 - abs(j))) / (0.02 + abs(t - limit) / limit);
            sum += w * texelFetch(uClouds, c, 0);
            weights += w;
        }
    oColor = sum / weights;
}
