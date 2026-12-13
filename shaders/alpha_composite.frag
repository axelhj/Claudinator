#version 460 core
layout(binding = 0) uniform sampler2DMS uAccumulation;
layout(binding = 5) uniform sampler2DMS uRevealage;
layout(location = 0) out vec4 oColor;
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 accum = texelFetch(uAccumulation, pixel, gl_SampleID);
    float reveal = texelFetch(uRevealage, pixel, gl_SampleID).r;
    oColor = vec4(accum.rgb / max(accum.a, 1e-5), 1.0 - reveal);
}
