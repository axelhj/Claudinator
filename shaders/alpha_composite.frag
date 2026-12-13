#version 460 core
layout(binding = 0) uniform sampler2DMS uRepresentation[3];
layout(binding = 3) uniform usampler2DMS uIdentity[3];
layout(binding = 6) uniform sampler2DMS uRepresentationDepth[3];
layout(location = 0) out vec4 oColor;
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 colour[3];
    float depth[3];
    uint id[3];
    for (int i = 0; i < 3; ++i) {
        colour[i] = texelFetch(uRepresentation[i], pixel, gl_SampleID);
        id[i] = texelFetch(uIdentity[i], pixel, gl_SampleID).r;
        depth[i] = texelFetch(uRepresentationDepth[i], pixel, gl_SampleID).r;
    }
    // Matching representations add linearly: .5 A + .5 B has full coverage.
    for (int i = 0; i < 3; ++i) {
        for (int j = i + 1; j < 3; ++j) {
            if (id[i] != 0u && id[i] == id[j]) {
                colour[i] += colour[j];
                depth[i] = max(depth[i], depth[j]);
                colour[j] = vec4(0.0);
                id[j] = 0u;
            }
        }
        colour[i] /= max(1.0, colour[i].a);
    }
    // Unrelated objects retain ordinary back-to-front alpha composition.
    for (int i = 0; i < 3; ++i) for (int j = i + 1; j < 3; ++j) {
        if (depth[i] > depth[j]) {
            vec4 c = colour[i]; colour[i] = colour[j]; colour[j] = c;
            float d = depth[i]; depth[i] = depth[j]; depth[j] = d;
        }
    }
    oColor = vec4(0.0);
    for (int i = 0; i < 3; ++i) oColor = colour[i] + (1.0 - colour[i].a) * oColor;
}
