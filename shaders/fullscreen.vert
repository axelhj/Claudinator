#version 460 core
#include "draw.glsl"
                                                                                      
                                                                                    

layout(location = 0) out vec2 vNdc;

void main() {
    vec2 p = vec2((vertexIndex << 1) & 2, vertexIndex & 2) * 2.0 - 1.0;
    vNdc = p;
    gl_Position = vec4(p, 0.0, 1.0);
}
