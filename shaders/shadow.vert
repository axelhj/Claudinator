#version 460 core
// Depth-only pass into one sun shadow cascade (same vertex layout and offset as pbr.vert).
// uv, material and windowId go along for the cut-out fence panels.

layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aUv;
layout(location = 4) in uint aMaterial;
layout(location = 5) in uint aWindowId;

uniform mat4 uLightViewProj;
uniform vec3 uOffset;  // mesh origin in render space

out vec2 vUv;
flat out uint vMaterial;
flat out uint vWindowId;

void main() {
    vUv = aUv;
    vMaterial = aMaterial;
    vWindowId = aWindowId;
    gl_Position = uLightViewProj * vec4(aPos + uOffset, 1.0);
}
