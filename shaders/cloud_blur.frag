#version 460 core
#include "draw.glsl"
                                                                                        
                                                                                           
                                                                     

layout(binding = 10) uniform sampler2D uClouds;                               
layout(binding = 11) uniform sampler2D uLimit;                     

layout(location = 0) out vec4 oColor;

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy), top = textureSize(uClouds, 0) - 1;
    float limit = texelFetch(uLimit, p, 0).r;
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            ivec2 c = clamp(p + ivec2(i, j), ivec2(0), top);
            float t = texelFetch(uLimit, c, 0).r;
            float w = float((2 - abs(i)) * (2 - abs(j))) / (0.02 + abs(t - limit) / limit);
            sum += w * texelFetch(uClouds, c, 0);
            weights += w;
        }
    oColor = sum / weights;
}
