#version 460 core
// Depth-only pass into one sun shadow cascade (same vertex layout and offset as pbr.vert).
// uv, material and windowId go along for the cut-out fence panels.

layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aUv;
layout(location = 4) in uint aMaterial;
layout(location = 5) in uint aWindowId;
layout(location = 6) in vec4 iPosYaw;     // instanced plants, as in pbr.vert
layout(location = 7) in vec4 iTintScale;

uniform mat4 uLightViewProj;
uniform vec3 uOffset;  // mesh origin in render space
uniform bool uInstanced;
uniform vec3 uFacing;  // side billboards turn to face this direction (the sun)

out vec2 vUv;
flat out uint vMaterial;
flat out uint vWindowId;

void main() {
    vUv = aUv;
    vMaterial = aMaterial;
    vWindowId = aWindowId;
    vec3 pos = aPos;
    if (uInstanced) {
        float yaw = iPosYaw.w;
        if (aMaterial == 18u && (aWindowId & 1u) == 0u) {  // Material::Impostor, side view
            vec2 d = normalize(uFacing.xz + vec2(1e-6, 0.0));
            yaw = atan(d.x, d.y);
        }
        float c = cos(yaw), s = sin(yaw);
        pos = vec3(mat2(c, -s, s, c) * pos.xz, pos.y).xzy * iTintScale.w + iPosYaw.xyz;
    }
    gl_Position = uLightViewProj * vec4(pos + uOffset, 1.0);
}
