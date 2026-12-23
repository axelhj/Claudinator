#version 460 core
#include "draw.glsl"
                                                                                      

layout(location = 0) in vec4 vColour;
layout(location = 0) out vec4 fragColor;

void main() { fragColor = vec4(vColour.rgb, 0.0); }
