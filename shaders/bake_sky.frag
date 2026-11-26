#version 460 core
// Bakes one face of the environment cubemap (src/sky.cpp): sky above the horizon, flat ground
// below, the clouds as seen from uEye. No sun disc: pbr.frag lights the sun analytically.
#include "common.glsl"
#include "clouds.glsl"

in vec2 vNdc;

uniform int uFace;  // +X, -X, +Y, -Y, +Z, -Z
uniform vec3 uEye;  // world position the clouds are seen from
uniform float uCloudTime;

out vec4 oColor;

// GL cube-map convention; must match sh::cubeDir in src/sh.hpp (tested there).
vec3 faceDir(int face, float u, float v) {
    switch (face) {
        case 0: return vec3(1.0, -v, -u);
        case 1: return vec3(-1.0, -v, u);
        case 2: return vec3(u, 1.0, v);
        case 3: return vec3(u, -1.0, -v);
        case 4: return vec3(u, -v, 1.0);
        default: return vec3(-u, -v, -1.0);
    }
}

void main() {
    vec3 dir = normalize(faceDir(uFace, vNdc.x, vNdc.y));
    if (dir.y < 0.0) {
        oColor = vec4(groundRadiance(), 1.0);
        return;
    }
    vec3 sky = skyRadiance(dir);
    vec4 clouds = marchClouds(uEye, dir, uCloudTime, 0.5);
    float t0 = (kCloudBase - uEye.y) / max(dir.y, 1e-3);
    float haze = smoothstep(0.02, 0.25, dir.y) * exp(-t0 / 14000.0);  // as sky.frag
    oColor = vec4(mix(sky, sky * clouds.a + clouds.rgb, haze), 1.0);
}
