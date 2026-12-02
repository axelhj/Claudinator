#version 460 core
// Smoke and fire: a soft round puff (lumpy by noise), smoke lit by the sun from the side its
// sphere-ish face turns to it plus the sky, fire as light (premultiplied, alpha 0: added).
// Faded where it cuts into the scene (the scene depth, reversed Z).
#include "common.glsl"
#include "noise.glsl"

in vec2 vUv;
in vec3 vWorldPos;
flat in vec4 vInfo;
uniform vec3 uEye, uRight, uUp;
uniform vec2 uNearFar;
layout(binding = 0) uniform sampler2D uSceneDepth;
out vec4 fragColor;

float viewDistance(float depth) {  // reversed Z, perspective far -> near
    float n = uNearFar.x, f = uNearFar.y;
    return n * f / (depth * (f - n) + n);
}

void main() {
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
    // Soft: fade over the last half metre in front of the scene.
    float scene = viewDistance(texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r);
    float here = viewDistance(gl_FragCoord.z);
    float soft = clamp((scene - here) / 0.5, 0.0, 1.0) * clamp((here - 0.5) / 2.5, 0.0, 1.0);  // and near the eye
    float fade = vInfo.y;
    if (vInfo.x > 0.5) {  // fire: hot yellow-white in the middle, red-orange out and late
        float heat = vInfo.z * (1.0 - fade) * (1.0 - 0.6 * r2);
        vec3 c = mix(vec3(1.0, 0.25, 0.04), vec3(1.0, 0.75, 0.35), heat) * (6.0 * heat + 1.0);
        float a = puff * soft * smoothstep(0.0, 0.1, fade) * (1.0 - fade) * 0.6;
        fragColor = vec4(c * a, 0.0);
        return;
    }
    vec3 toEye = normalize(uEye - vWorldPos);
    vec3 n = normalize(uRight * vUv.x + uUp * vUv.y + toEye * sqrt(max(1.0 - r2, 0.0)));
    vec3 albedo = vec3(0.025 + 0.4 * vInfo.z * vInfo.z);  // oily black .. grey
    vec3 light = kSunColor * kSunIlluminance / PI * (0.35 + 0.65 * max(dot(n, kSunDir), 0.0)) + skyRadiance(vec3(0, 1, 0));
    float a = puff * soft * smoothstep(0.0, 0.08, fade) * (1.0 - fade) * 0.85;
    fragColor = vec4(nightLight(albedo * light) * a, a);
}
