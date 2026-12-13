#version 460 core
                                                                                             
                                                                                  
#include "common.glsl"
#include "foliage.glsl"

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;
in vec3 vColor;
flat in uint vMaterial;
flat in uint vWindowId;

layout(binding = 3) uniform sampler2DArray uAlbedo;
uniform mat3 uBakeView;                           

layout(location = 0) out vec4 oAlbedo;
layout(location = 1) out vec4 oNormal;

void main() {
    bool leaf = vMaterial == kLeavesMaterial;
    float shade = leaf ? foliageLeaf(vWindowId, vUv) : 1.0;
    if (shade <= 0.0 || foliageAlpha < 0.5) discard;
    vec3 base = vColor * texture(uAlbedo, vec3(vUv / kMaterialTile, float(vMaterial))).rgb * shade;
    if (leaf && (vWindowId & 15u) == 7u) base = vColor * shade;             
    vec3 n = normalize(uBakeView * normalize(vNormal));
    if (!leaf && !gl_FrontFacing) n = -n;
    oAlbedo = vec4(base, 1.0);
    oNormal = vec4(n * 0.5 + 0.5, 1.0);
}
