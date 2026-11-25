#version 460 core
// Bakes one face of the environment cubemap (src/sky.cpp): sky above the horizon, flat ground
// below. No sun disc: pbr.frag lights the sun analytically.
#include "common.glsl"

in vec2 vNdc;

uniform int uFace;  // +X, -X, +Y, -Y, +Z, -Z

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
    oColor = vec4(dir.y >= 0.0 ? skyRadiance(dir) : groundRadiance(), 1.0);
}
