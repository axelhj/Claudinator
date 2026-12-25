#include "alpha_layers.glsl"

layout(binding = 1) uniform sampler2D uAlphaColour0;
layout(binding = 3) uniform sampler2D uAlphaColour1;
layout(binding = 4) uniform sampler2D uAlphaColour2;
layout(binding = 6) uniform usampler2D uAlphaId0;
layout(binding = 7) uniform usampler2D uAlphaId1;
layout(binding = 9) uniform usampler2D uAlphaId2;
layout(binding = 12) uniform sampler2D uAlphaDepth0;
layout(binding = 13) uniform sampler2D uAlphaDepth1;
layout(binding = 14) uniform sampler2D uAlphaDepth2;

layout(binding = 15) uniform sampler2D uAlphaColour3;
layout(binding = 16) uniform usampler2D uAlphaId3;
layout(binding = 17) uniform sampler2D uAlphaDepth3;

vec4 foregroundAlpha(ivec2 pixel, float behindDepth) {
    float depth[4] = float[4](texelFetch(uAlphaDepth0, pixel, 0).r, texelFetch(uAlphaDepth1, pixel, 0).r,
                               texelFetch(uAlphaDepth2, pixel, 0).r, texelFetch(uAlphaDepth3, pixel, 0).r);
    if (max(max(depth[0], depth[1]), max(depth[2], depth[3])) <= behindDepth) return vec4(0.0);
    uint id[4] = uint[4](texelFetch(uAlphaId0, pixel, 0).r, texelFetch(uAlphaId1, pixel, 0).r,
                         texelFetch(uAlphaId2, pixel, 0).r, texelFetch(uAlphaId3, pixel, 0).r);
    if ((id[0] | id[1] | id[2] | id[3]) == 0u) return vec4(0.0);
    vec4 colour[4] = vec4[4](texelFetch(uAlphaColour0, pixel, 0), texelFetch(uAlphaColour1, pixel, 0),
                               texelFetch(uAlphaColour2, pixel, 0), texelFetch(uAlphaColour3, pixel, 0));
    return compositeAlphaLayers(colour, depth, id, behindDepth);
}
