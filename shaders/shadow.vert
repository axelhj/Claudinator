#version 460 core
// Depth-only pass into one sun shadow cascade (same vertex layout as pbr.vert).

layout(location = 0) in vec3 aPos;

uniform mat4 uLightViewProj;

void main() {
    gl_Position = uLightViewProj * vec4(aPos, 1.0);
}
