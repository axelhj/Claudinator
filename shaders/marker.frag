#version 460 core
                                                                                      

in vec4 vColour;
out vec4 fragColor;

void main() { fragColor = vec4(vColour.rgb, 0.0); }
