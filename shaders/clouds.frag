#version 460 core
// The cloud layer at half resolution (src/cloud_pass.hpp; cloud_up.frag composites it over
// everything drawn): each ray marches the layer up to the scene's depth, so the camera can fly
// into and above the clouds and buildings in front of them hide them.
#include "common.glsl"
#include "clouds.glsl"

in vec2 vNdc;

layout(binding = 5) uniform sampler2D uSceneDepth;  // resolved opaque depth (reversed Z)
uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;
uniform vec2 uRenderOrigin;  // world xz of the render-space origin
uniform float uCloudTime;    // seconds on the cloud clock

layout(location = 0) out vec4 oColor;  // light, transmittance
layout(location = 1) out float oLimit;  // the march limit (m), for the composite

const float kSkyLimit = 1e6;  // = cloud_up.frag

uint pixelHash(uvec2 p) {
    uint n = (p.x * 0x9e3779b9u) ^ (p.y * 0x85ebca6bu);
    n = (n ^ (n >> 16u)) * 0x7feb352du;
    n = (n ^ (n >> 15u)) * 0x846ca68bu;
    return n ^ (n >> 16u);
}

float stepOffset(uvec2 p) {
    // Every 2x2 group covers all four quarters of a ray step. A permuted order and an
    // independent offset within each quarter break up stripes without temporal flicker.
    uint block = pixelHash(p >> 1u);
    uint sampleId = (p.x & 1u) | ((p.y & 1u) << 1u);
    uint quarter = (sampleId * (1u + 2u * ((block >> 2u) & 1u)) + block) & 3u;
    float within = float(pixelHash(p + uvec2(71u, 137u)) >> 8u) * (1.0 / 16777216.0);
    return 0.25 * (float(quarter) + within);
}

void main() {
    vec4 near = uInvViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(near.xyz / near.w - uCameraPos);
    ivec2 full = min(ivec2(gl_FragCoord.xy) * 2, textureSize(uSceneDepth, 0) - 1);
    float d = texelFetch(uSceneDepth, full, 0).r;
    float maxT = 1e9;
    if (d > 0.0) {
        vec4 p = uInvViewProj * vec4(vNdc, d, 1.0);
        maxT = length(p.xyz / p.w - uCameraPos);
    }
    float jitter = stepOffset(uvec2(gl_FragCoord.xy));
    vec3 origin = vec3(uRenderOrigin.x, 0.0, uRenderOrigin.y) + uCameraPos;
    oColor = marchClouds(origin, dir, uCloudTime, jitter, maxT);
    oLimit = min(maxT, kSkyLimit);
}
