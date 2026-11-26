#version 460 core
// Bakes a tree impostor (src/impostors.hpp): the model's LOD 0 mesh in an orthographic view,
// writing its albedo (as pbr.frag would compute it) and its normal in view space.
#include "common.glsl"
#include "foliage.glsl"

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;
in vec3 vColor;
flat in uint vMaterial;
flat in uint vWindowId;

layout(binding = 3) uniform sampler2DArray uAlbedo;
uniform mat3 uBakeView;  // world -> view rotation

layout(location = 0) out vec4 oAlbedo;
layout(location = 1) out vec4 oNormal;

void main() {
    bool leaf = vMaterial == kLeavesMaterial;
    float shade = leaf ? foliageLeaf(vWindowId, vUv) : 1.0;
    if (shade <= 0.0) discard;
    vec3 base = vColor * texture(uAlbedo, vec3(vUv / kMaterialTile, float(vMaterial))).rgb * shade;
    if (leaf && (vWindowId & 15u) == 7u) base = vColor * shade;  // blossoms
    vec3 n = normalize(uBakeView * normalize(vNormal));
    if (!leaf && !gl_FrontFacing) n = -n;
    oAlbedo = vec4(base, 1.0);
    oNormal = vec4(n * 0.5 + 0.5, 1.0);
}
