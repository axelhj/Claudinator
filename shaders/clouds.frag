#version 460 core
#include "draw.glsl"
                                                                                           
                                                                                               
                                                                      
#include "common.glsl"
#include "clouds.glsl"

layout(location = 0) in vec2 vNdc;

layout(binding = 5) uniform sampler2D uSceneDepth;                                       

layout(location = 0) out vec4 oColor;                         
layout(location = 1) out float oLimit;                                           

const float kSkyLimit = 1e6;                    

void main() {
    if (uSunshine >= 1.0) {
        oColor = vec4(0.0, 0.0, 0.0, 1.0);
        oLimit = kSkyLimit;
        return;
    }

    vec4 farPoint = uInvViewProj * vec4(vNdc, 0.0, 1.0);
    vec3 dir = normalize(farPoint.xyz - uCameraPos * farPoint.w);
    ivec2 fullSize = uSceneSize;
    ivec2 full = clamp(ivec2((0.5 * vNdc + 0.5) * vec2(fullSize)), ivec2(0), fullSize - 1);
    float d = texelFetch(uSceneDepth, full, 0).r;
    float maxT = 1e9;
    if (d > 0.0) {
        vec2 sampleNdc = (vec2(full) + 0.5) * 2.0 / vec2(fullSize) - 1.0;
        vec4 p = uInvViewProj * vec4(sampleNdc, d, 1.0);
        maxT = length(p.xyz - uCameraPos * p.w) / p.w;
    }
    // Distribute march phases across each blur footprint to hide the step planes.
    float jitter = fract(52.982 * fract(dot(gl_FragCoord.xy, vec2(.06711056, .00583715))));
    vec3 origin = vec3(uRenderOrigin.x, 0.0, uRenderOrigin.y) + uCameraPos;
    oColor = marchClouds(origin, dir, uCloudTime, jitter, maxT);
    oColor = mix(oColor, vec4(0.0, 0.0, 0.0, 1.0), mix(0.84 * uDaylight.w, 1.0, uSunshine));
    oLimit = min(maxT, kSkyLimit);
}
