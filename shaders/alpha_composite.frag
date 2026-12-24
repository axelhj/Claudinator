#version 460 core
#include "draw.glsl"
layout(binding = 0) uniform sampler2D uRepresentation[3];
layout(binding = 3) uniform usampler2D uIdentity[3];
layout(binding = 6) uniform sampler2D uRepresentationDepth[3];
layout(location = 0) out vec4 oColor;
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 colour[3];
    float depth[3];
    uint id[3];
    id[0] = texelFetch(uIdentity[0], pixel, 0).r;
    id[1] = texelFetch(uIdentity[1], pixel, 0).r;
    id[2] = texelFetch(uIdentity[2], pixel, 0).r;
    if ((id[0] | id[1] | id[2]) == 0u) discard;
    colour[0] = texelFetch(uRepresentation[0], pixel, 0);
    colour[1] = texelFetch(uRepresentation[1], pixel, 0);
    colour[2] = texelFetch(uRepresentation[2], pixel, 0);
    depth[0] = texelFetch(uRepresentationDepth[0], pixel, 0).r;
    depth[1] = texelFetch(uRepresentationDepth[1], pixel, 0).r;
    depth[2] = texelFetch(uRepresentationDepth[2], pixel, 0).r;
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
