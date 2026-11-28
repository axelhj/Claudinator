#version 460 core
// Mission markers (markers.cpp): positions (render space) and premultiplied colours pulled from
// a storage buffer, two vec4 per vertex.

layout(std430, binding = 0) readonly buffer Verts { vec4 verts[]; };
uniform mat4 uViewProj;

out vec4 vColour;

void main() {
    vColour = verts[gl_VertexID * 2 + 1];
    gl_Position = uViewProj * vec4(verts[gl_VertexID * 2].xyz, 1.0);
}
