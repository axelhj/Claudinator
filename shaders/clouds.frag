#version 460 core
                                                                                           
                                                                                               
                                                                      
#include "common.glsl"
#include "clouds.glsl"

in vec2 vNdc;

layout(binding = 5) uniform sampler2D uSceneDepth;                                       
uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;
uniform vec2 uRenderOrigin;                                        
uniform float uCloudTime;                                 

layout(location = 0) out vec4 oColor;                         
layout(location = 1) out float oLimit;                                           

const float kSkyLimit = 1e6;                    

uint pixelHash(uvec2 p) {
    uint n = (p.x * 0x9e3779b9u) ^ (p.y * 0x85ebca6bu);
    n = (n ^ (n >> 16u)) * 0x7feb352du;
    n = (n ^ (n >> 15u)) * 0x846ca68bu;
    return n ^ (n >> 16u);
}

float stepOffset(uvec2 p) {
                                                                              
                                                                              
    return float(pixelHash(p + uvec2(71u, 137u)) >> 8u) * (1.0 / 16777216.0);
}

void main() {
    vec4 near = uInvViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(near.xyz / near.w - uCameraPos);
    ivec2 full = min(ivec2(gl_FragCoord.xy) * 2, textureSize(uSceneDepth, 0) - 1);
    float d = texelFetch(uSceneDepth, full, 0).r;
    float maxT = 1e9;
    if (d > 0.0) {
        vec4 p = uInvViewProj * vec4(vNdc, d, 1.0);
        maxT = length(p.xyz / p.w - uCameraPos);
    }
    float jitter = stepOffset(uvec2(gl_FragCoord.xy));
    vec3 origin = vec3(uRenderOrigin.x, 0.0, uRenderOrigin.y) + uCameraPos;
    oColor = marchClouds(origin, dir, uCloudTime, jitter, maxT);
    oLimit = min(maxT, kSkyLimit);
}
