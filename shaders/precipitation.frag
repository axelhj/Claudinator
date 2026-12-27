#version 460 core
layout(early_fragment_tests) in;
layout(location = 0) in vec2 vUv;
layout(location = 1) flat in vec4 vColour;
layout(location = 0) out vec4 oColour;

void main() {
    float a = vColour.a * (1. - smoothstep(.08, 1., dot(vUv, vUv)));
    oColour = vec4(vColour.rgb * a, a);
}
