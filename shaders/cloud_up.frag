#version 460 core
// Composites the half-resolution clouds (src/cloud_pass.hpp) over the scene, blended (ONE,
// SRC_ALPHA): of the four half-size texels round the pixel, those whose march limit is near
// this pixel's own (its depth) count most, so clouds keep to building and hill edges.

#include "daylight.glsl"

in vec2 vNdc;

layout(binding = 5) uniform sampler2D uSceneDepth;  // resolved opaque depth (reversed Z)
layout(binding = 10) uniform sampler2D uClouds;     // rgb light, a transmittance
layout(binding = 11) uniform sampler2D uLimit;      // march limit (m)
uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;

out vec4 oColor;

const float kSkyLimit = 1e6;  // = clouds.frag

void main() {
    float d = texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r;
    float limit = kSkyLimit;
    if (d > 0.0) {
        vec4 p = uInvViewProj * vec4(vNdc, d, 1.0);
        limit = min(length(p.xyz / p.w - uCameraPos), kSkyLimit);
    }
    vec2 h = gl_FragCoord.xy * 0.5 - 0.5;  // in half-size texels
    ivec2 base = ivec2(floor(h)), top = textureSize(uClouds, 0) - 1;
    vec2 f = h - vec2(base);
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            ivec2 c = clamp(base + ivec2(i, j), ivec2(0), top);
            float bilinear = (i == 0 ? 1.0 - f.x : f.x) * (j == 0 ? 1.0 - f.y : f.y) + 1e-3;
            float t = texelFetch(uLimit, c, 0).r;
            float w = bilinear / (0.02 + abs(t - limit) / limit);
            sum += w * texelFetch(uClouds, c, 0);
            weights += w;
        }
    vec4 clouds = sum / weights;
    if (clouds.a >= 0.999) discard;
    oColor = vec4(nightLight(clouds.rgb), clouds.a);
}
