#version 460 core
// Vertex layout = struct Vertex in src/scene.hpp.

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;        // metres along the surface
layout(location = 3) in vec3 aColor;     // linear tint
layout(location = 4) in uint aMaterial;  // material array layer

uniform mat4 uViewProj;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUv;
out vec3 vColor;
flat out uint vMaterial;

void main() {
    vWorldPos = aPos;
    vNormal = aNormal;
    vUv = aUv;
    vColor = aColor;
    vMaterial = aMaterial;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
