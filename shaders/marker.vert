#version 460 core
#include "draw.glsl"
                                                                                                
                                         

layout(BUFFER_SET std430, binding = 0) readonly buffer Verts { vec4 verts[]; };

layout(location = 0) out vec4 vColour;

void main() {
    vColour = verts[vertexIndex * 2 + 1];
    gl_Position = uViewProj * vec4(verts[vertexIndex * 2].xyz, 1.0);
}
