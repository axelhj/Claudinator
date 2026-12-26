#version 460 core
#include "draw.glsl"
                                                                                             
                                                                                           
                                                                    
#include "common.glsl"
#include "noise.glsl"

layout(location = 2) in vec2 vUv;
layout(location = 0) in vec3 vWorldPos;
layout(location = 9) flat in vec4 vInfo;
layout(binding = 5) uniform sampler2D uSceneDepth;
layout(location = 0) out vec4 fragColor;

float viewDistance(float depth) {                                        
    float n = uNearFar.x, f = uNearFar.y;
    return n * f / (depth * (f - n) + n);
}

void main() {
    if (vInfo.x > 2.5) {
        // Thin angular glass fragments catch the light as they turn.
        float edge = .35 * (1.0 - vUv.y) - abs(vUv.x + .21 * vUv.y);
        if (edge < 0.0) discard;
        float glint = pow(abs(cos(vInfo.w + 9.0 * vInfo.y)), 8.0);
        float a = (.36 + .36 * glint + .18 * step(edge, .09)) * (1.0 - vInfo.y);
        vec3 glass = nightLight(vec3(.58, .81, .94) * vInfo.z + vec3(glint));
        fragColor = vec4(glass * a, a);
        return;
    }
    if (vInfo.x > 1.5) {
        float a = .72 * (1.0 - vInfo.y);
        vec3 red = nightLight(vec3(.48, .016, .025) * vInfo.z);
        fragColor = vec4(red * a, a);
        return;
    }
    float r2 = dot(vUv, vUv);
    if (r2 > 1.0) discard;
    float lumps = periodicNoise(vUv * 2.5 + vInfo.w * 3.7, ivec2(64), 11);
    float puff = smoothstep(1.0, 0.25, r2 + 0.35 * (lumps - 0.5));
                                                                 
    float scene = viewDistance(texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r);
    float here = viewDistance(gl_FragCoord.z);
    float soft = clamp((scene - here) / 0.5, 0.0, 1.0) * clamp((here - 0.5) / 2.5, 0.0, 1.0);                     
    float fade = vInfo.y;
    if (vInfo.x > 0.5) {                                                                  
        float heat = vInfo.z * (1.0 - fade) * (1.0 - 0.6 * r2);
        vec3 c = mix(vec3(1.0, 0.25, 0.04), vec3(1.0, 0.75, 0.35), heat) * (6.0 * heat + 1.0);
        float a = puff * soft * smoothstep(0.0, 0.1, fade) * (1.0 - fade) * 0.6;
        fragColor = vec4(c * a, 0.0);
        return;
    }
    vec3 toEye = normalize(uEye - vWorldPos);
    vec3 n = normalize(uRight * vUv.x + uUp * vUv.y + toEye * sqrt(max(1.0 - r2, 0.0)));
    vec3 albedo = vec3(0.025 + 0.4 * vInfo.z * vInfo.z);                       
    vec3 light = kSunColor * kSunIlluminance / PI * (0.35 + 0.65 * max(dot(n, kSunDir), 0.0)) + skyRadiance(vec3(0, 1, 0));
    float a = puff * soft * smoothstep(0.0, 0.08, fade) * (1.0 - fade) * 0.85;
    fragColor = vec4(nightLight(albedo * light) * a, a);
}
