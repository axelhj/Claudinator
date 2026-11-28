#version 460 core
// Mission markers: additive light (premultiplied, so alpha is already in the colour).

in vec4 vColour;
out vec4 fragColor;

void main() { fragColor = vec4(vColour.rgb, 0.0); }
