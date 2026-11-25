#version 460 core
// Depth-only pass into one sun shadow cascade (same vertex layout and offset as pbr.vert).

layout(location = 0) in vec3 aPos;

uniform mat4 uLightViewProj;
uniform vec3 uOffset;  // mesh origin in render space

void main() {
    gl_Position = uLightViewProj * vec4(aPos + uOffset, 1.0);
}
