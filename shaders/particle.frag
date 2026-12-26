#version 460 core
#include "draw.glsl"
                                                                                             
                                                                                           
                                                                    
#include "common.glsl"
#include "noise.glsl"

layout(location = 2) in vec2 vUv;
layout(location = 0) in vec3 vWorldPos;
layout(location = 9) flat in vec4 vInfo;
layout(location = 10) flat in float vRadius;
layout(binding = 5) uniform sampler2D uSceneDepth;
layout(location = 0) out vec4 fragColor;

float viewDistance(float depth) {                                        
    float n = uNearFar.x, f = uNearFar.y;
    return n * f / (depth * (f - n) + n);
}

void main() {
    if (vInfo.x > 3.5) {
        float r2 = dot(vUv,vUv);
        if (r2 >= 1.0) discard;
        float age = vInfo.y;
        vec2 flow = vUv * 2.25 + vec2(vInfo.w + age, -2.7 * age);
        float curl = periodicNoise(flow,ivec2(64),17);
        float detail = periodicNoise(flow * 2.6 + vec2(curl,age*3.0),ivec2(64),23);
        float field = 0.72 - r2 + .76 * (curl - .5) + .38 * (detail - .5);
        // Integrate the visible chord of the turbulent plume up to scene depth.
        float chord = sqrt(max(0.0,field)) * vRadius;
        float scene = viewDistance(texelFetch(uSceneDepth,ivec2(gl_FragCoord.xy),0).r);
        float here = viewDistance(gl_FragCoord.z);
        float lengthInside = clamp(scene - here + chord,0.0,2.0 * chord);
        float density = lengthInside / vRadius * smoothstep(.05,.4,field)
                      * (1.0-smoothstep(.25,1.0,age)) * smoothstep(.25,.95,here);
        float heat = clamp(vInfo.z + .42 * (detail-.5) - .55*age - .45*r2,0.0,1.0);
        vec3 fire = mix(vec3(.65,.025,.002),vec3(3.2,.43,.018),smoothstep(.0,.54,heat));
        fire = mix(fire,vec3(6.8,4.6,1.45),smoothstep(.46,1.0,heat));
        float alpha = 1.0 - exp(-.48*density);
        fragColor = vec4(fire*alpha,alpha);
        return;
    }
    if (vInfo.x > 2.5) {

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
