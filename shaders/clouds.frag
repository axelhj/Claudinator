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
    // A random step offset per pixel turns banding into fine grain.
    uvec2 q = uvec2(gl_FragCoord.xy);
    uint hsh = (q.x * 1973u + q.y * 9277u) * 26699u;
    hsh ^= hsh >> 15; hsh *= 0x2c1b3c6du; hsh ^= hsh >> 12;
    float jitter = float(hsh & 0xffffu) / 65536.0;
    vec3 origin = vec3(uRenderOrigin.x, 0.0, uRenderOrigin.y) + uCameraPos;
    oColor = marchClouds(origin, dir, uCloudTime, jitter, maxT);
    oLimit = min(maxT, kSkyLimit);
}
