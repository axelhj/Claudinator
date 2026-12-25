#version 460 core
#include "draw.glsl"
                                                                                           
                                                                                            
                                                                                      

#include "daylight.glsl"
#include "cloud_layer.glsl"
#include "foreground_alpha.glsl"

layout(location = 0) in vec2 vNdc;

layout(binding = 5) uniform sampler2D uSceneDepth;                                       
layout(binding = 10) uniform sampler2D uClouds;                                  
layout(binding = 11) uniform sampler2D uLimit;                        

layout(location = 0) out vec4 oColor;

const float kSkyLimit = 1e6;                  

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 farPoint = uInvViewProj * vec4(vNdc, 0.0, 1.0);
    vec3 ray = normalize(farPoint.xyz - uCameraPos * farPoint.w);
    vec2 layer = cloudLayerInterval(uCameraPos.y, ray.y);
    if (layer.y <= layer.x) discard;
    float d = texelFetch(uSceneDepth, pixel, 0).r;
    float limit = kSkyLimit;
    if (d > 0.0) {
        vec4 p = uInvViewProj * vec4(vNdc, d, 1.0);
        limit = min(length(p.xyz - uCameraPos * p.w) / p.w, kSkyLimit);
    }
    if (limit <= layer.x) discard;
    vec2 h = (0.5 * vNdc + 0.5) * vec2(textureSize(uClouds, 0)) - 0.5;
    ivec2 base = ivec2(floor(h)), top = textureSize(uClouds, 0) - 1;
    vec2 f = h - vec2(base);
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            ivec2 c = clamp(base + ivec2(i, j), ivec2(0), top);
            float bilinear = (i == 0 ? 1.0 - f.x : f.x) * (j == 0 ? 1.0 - f.y : f.y) + 1e-3;
            float t = texelFetch(uLimit, c, 0).r;
            float w = bilinear / (0.02 + abs(t - limit) / limit);
            sum += w * texelFetch(uClouds, c, 0);
            weights += w;
        }
    vec4 clouds = sum / weights;
    if (clouds.a >= 0.999) discard;
    vec4 foreground = vec4(0.0);
    if (layer.x > 0.0) {
        vec4 entry = uModel * vec4(uCameraPos + ray * layer.x, 1.0);
        foreground = foregroundAlpha(pixel, entry.z / entry.w);
    }
    // The blend retains T times the scene. Restore the remaining foreground coverage.
    oColor = vec4(nightLight(clouds.rgb) * (1.0 - foreground.a) + foreground.rgb * (1.0 - clouds.a), clouds.a);
}
