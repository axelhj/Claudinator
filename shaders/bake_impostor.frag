#version 460 core
#include "draw.glsl"
                                                                                             
                                                                                  
#include "common.glsl"
#include "foliage.glsl"

layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) in vec3 vColor;
layout(location = 4) flat in uint vMaterial;
layout(location = 5) flat in uint vWindowId;

layout(binding = 3) uniform sampler2DArray uAlbedo;

layout(location = 0) out vec4 oAlbedo;
layout(location = 1) out vec4 oNormal;

void main() {
    bool leaf = vMaterial == kLeavesMaterial;
    if (leaf && (vWindowId & 15u) == 5u) discard;
    float shade = leaf ? foliageLeaf(vWindowId, vUv) : 1.0;
    if (shade <= 0.0 || foliageAlpha < 0.5) discard;
    // Match the inexpensive middle-tree palette, independent of edge-facing normals.
    vec3 pigment = leaf ? kCanopyPigment : vec3(0.24, 0.18, 0.12);
    float canopy = leaf ? mix(0.65, 1.0, smoothstep(-0.4, 0.6, vNormal.y)) : 1.0;
    vec3 base = vColor * pigment * shade * canopy;
    vec3 n = normalize(uBakeView * normalize(vNormal));
    if (!leaf && !gl_FrontFacing) n = -n;
    oAlbedo = vec4(base, 1.0);
    oNormal = vec4(n * 0.5 + 0.5, 1.0);
}
