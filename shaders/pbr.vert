#version 460 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;     // linear base colour
layout(location = 3) in vec2 aMaterial;  // x roughness, y metallic

uniform mat4 uViewProj;

out vec3 vWorldPos;
out vec3 vNormal;
out vec3 vColor;
out vec2 vMaterial;

void main() {
    vWorldPos = aPos;
    vNormal = aNormal;
    vColor = aColor;
    vMaterial = aMaterial;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
