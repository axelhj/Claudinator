#version 460 core
#include "draw.glsl"
                                                                                                
                                         

#ifdef MARKER_VERTEX_INPUT
layout(location = 0) in vec4 aPosition;
layout(location = 1) in vec4 aColour;
#else
layout(BUFFER_SET std430, binding = 0) readonly buffer Verts { vec4 verts[]; };
#endif

layout(location = 0) out vec4 vColour;

void main() {
#ifdef MARKER_VERTEX_INPUT
    vColour = aColour;
    gl_Position = uViewProj * aPosition;
#else
    vColour = verts[vertexIndex * 2 + 1];
    gl_Position = uViewProj * vec4(verts[vertexIndex * 2].xyz, 1.0);
#endif
}
