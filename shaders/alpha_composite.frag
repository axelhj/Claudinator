#version 460 core
#include "alpha_layers.glsl"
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
    oColor = compositeAlphaLayers(colour, depth, id, 0.0);
}
