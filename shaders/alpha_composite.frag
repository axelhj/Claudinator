#version 460 core
#include "alpha_layers.glsl"
layout(binding = 0) uniform sampler2D uRepresentation[4];
layout(binding = 4) uniform usampler2D uIdentity[4];
layout(binding = 8) uniform sampler2D uRepresentationDepth[4];
layout(location = 0) out vec4 oColor;
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 colour[4];
    float depth[4];
    uint id[4];
    id[0] = texelFetch(uIdentity[0], pixel, 0).r;
    id[1] = texelFetch(uIdentity[1], pixel, 0).r;
    id[2] = texelFetch(uIdentity[2], pixel, 0).r;
    id[3] = texelFetch(uIdentity[3], pixel, 0).r;
    if ((id[0] | id[1] | id[2] | id[3]) == 0u) discard;
    colour[0] = texelFetch(uRepresentation[0], pixel, 0);
    colour[1] = texelFetch(uRepresentation[1], pixel, 0);
    colour[2] = texelFetch(uRepresentation[2], pixel, 0);
    colour[3] = id[3] != 0u ? texelFetch(uRepresentation[3], pixel, 0) : vec4(0.0);
    depth[0] = texelFetch(uRepresentationDepth[0], pixel, 0).r;
    depth[1] = texelFetch(uRepresentationDepth[1], pixel, 0).r;
    depth[2] = texelFetch(uRepresentationDepth[2], pixel, 0).r;
    depth[3] = id[3] != 0u ? texelFetch(uRepresentationDepth[3], pixel, 0).r : 0.0;
    oColor = compositeAlphaLayers(colour, depth, id, 0.0);
}
