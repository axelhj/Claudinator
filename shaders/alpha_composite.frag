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
    for (int i = 0; i < 3; ++i) id[i] = texelFetch(uIdentity[i], pixel, gl_SampleID).r;
    if ((id[0] | id[1] | id[2]) == 0u) discard;
    for (int i = 0; i < 3; ++i) {
        colour[i] = texelFetch(uRepresentation[i], pixel, gl_SampleID);
        depth[i] = texelFetch(uRepresentationDepth[i], pixel, gl_SampleID).r;
    }
    // Complementary representations share coverage but keep their own surface depths.
    float weight[3];
    for (int i = 0; i < 3; ++i) {
        float total = 0.0;
        for (int j = 0; j < 3; ++j) if (id[j] == id[i]) total += colour[j].a;
        weight[i] = 1.0 / max(1.0, total);
    }
    oColor = vec4(0.0);
    for (int i = 0; i < 3; ++i) {
        int a = (i + 1) % 3, b = (i + 2) % 3;
        float fa = id[a] != id[i] && (depth[a] > depth[i] || (depth[a] == depth[i] && a > i)) ? colour[a].a * weight[a] : 0.0;
        float fb = id[b] != id[i] && (depth[b] > depth[i] || (depth[b] == depth[i] && b > i)) ? colour[b].a * weight[b] : 0.0;
        float visible = id[a] == id[b] ? 1.0 - fa - fb : (1.0 - fa) * (1.0 - fb);
        oColor += colour[i] * (weight[i] * visible);
    }
}
