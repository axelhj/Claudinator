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

vec4 foregroundAlpha(ivec2 pixel, float behindDepth) {
    float depth[3] = float[3](texelFetch(uAlphaDepth0, pixel, 0).r, texelFetch(uAlphaDepth1, pixel, 0).r,
                               texelFetch(uAlphaDepth2, pixel, 0).r);
    if (max(depth[0], max(depth[1], depth[2])) <= behindDepth) return vec4(0.0);
    uint id[3] = uint[3](texelFetch(uAlphaId0, pixel, 0).r, texelFetch(uAlphaId1, pixel, 0).r,
                         texelFetch(uAlphaId2, pixel, 0).r);
    if ((id[0] | id[1] | id[2]) == 0u) return vec4(0.0);
    vec4 colour[3] = vec4[3](texelFetch(uAlphaColour0, pixel, 0), texelFetch(uAlphaColour1, pixel, 0),
                               texelFetch(uAlphaColour2, pixel, 0));
    return compositeAlphaLayers(colour, depth, id, behindDepth);
}
