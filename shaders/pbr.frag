#version 460 core
// Forward PBR: GGX specular + Lambert diffuse from the sun (with cascaded PCF shadows),
// hemisphere ambient, height fog.
// Output is linear HDR; tonemap.frag maps it to the display.
#include "common.glsl"

in vec3 vWorldPos;
in vec3 vNormal;
in vec3 vColor;
in vec2 vMaterial;

uniform vec3 uCameraPos;
uniform vec3 uCameraForward;

// Sun shadows: 2 cascades in one depth array with hardware depth compare.
const int kCascades = 2;
layout(binding = 1) uniform sampler2DArrayShadow uShadowMap;
uniform mat4 uShadowMatrix[kCascades];  // world -> [0,1]^3 shadow-map coordinates
uniform float uShadowFar[kCascades];     // view depth where each cascade ends
uniform float uShadowTexel[kCascades];   // world size of one texel

out vec4 oColor;

// 3x3 taps of bilinear 2x2 compares: a smooth ~4-texel-wide penumbra.
float sampleCascade(int i, vec3 pos, vec3 n) {
    // Normal offset scaled by texel size keeps flat and sloped surfaces free of acne.
    vec3 p = (uShadowMatrix[i] * vec4(pos + n * (1.5 * uShadowTexel[i]), 1.0)).xyz;
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0).xy);
    float lit = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            lit += texture(uShadowMap, vec4(p.xy + vec2(x, y) * texel, float(i), p.z));
    return lit / 9.0;
}

// 1 = fully lit by the sun. Blends cascades near the split and fades out past the last one.
float sunShadow(vec3 pos, vec3 n) {
    float depth = dot(pos - uCameraPos, uCameraForward);
    for (int i = 0; i < kCascades; ++i) {
        float far = uShadowFar[i];
        if (depth > far) continue;
        float band = 0.15 * far;
        float s = sampleCascade(i, pos, n);
        float t = smoothstep(far - band, far, depth);
        if (t <= 0.0) return s;
        float next = i + 1 < kCascades ? sampleCascade(i + 1, pos, n) : 1.0;
        return mix(s, next, t);
    }
    return 1.0;
}

float distributionGGX(float NdotH, float a) {
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}

// Height-correlated Smith visibility, V = G / (4 NdotL NdotV).
float visibilitySmith(float NdotL, float NdotV, float a) {
    float a2 = a * a;
    float sv = NdotL * sqrt(NdotV * NdotV * (1.0 - a2) + a2);
    float sl = NdotV * sqrt(NdotL * NdotL * (1.0 - a2) + a2);
    return 0.5 / max(sv + sl, 1e-5);
}

vec3 fresnelSchlick(float cosTheta, vec3 f0) {
    return f0 + (1.0 - f0) * pow(1.0 - cosTheta, 5.0);
}

// Split-sum environment BRDF, analytic fit (Karis, "Physically Based Shading on Mobile").
vec3 envBRDF(vec3 f0, float roughness, float NdotV) {
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04) * a004 + r.zw;
    return f0 * ab.x + ab.y;
}

void main() {
    vec3 n = normalize(vNormal);
    vec3 v = normalize(uCameraPos - vWorldPos);
    if (!gl_FrontFacing) n = -n;
    float roughness = clamp(vMaterial.x, 0.04, 1.0);
    float metallic = clamp(vMaterial.y, 0.0, 1.0);
    float a = roughness * roughness;

    vec3 base = vColor;
    vec3 f0 = mix(vec3(0.04), base, metallic);
    vec3 diffuseColor = base * (1.0 - metallic);
    float NdotV = max(dot(n, v), 1e-4);

    // Sun.
    vec3 l = kSunDir;
    vec3 h = normalize(l + v);
    float NdotL = max(dot(n, l), 0.0);
    float NdotH = max(dot(n, h), 0.0);
    vec3 F = fresnelSchlick(max(dot(v, h), 0.0), f0);
    vec3 spec = F * distributionGGX(NdotH, a) * visibilitySmith(NdotL, NdotV, a);
    vec3 diffuse = (1.0 - F) * diffuseColor / PI;
    float shadow = NdotL > 0.0 ? sunShadow(vWorldPos, n) : 0.0;
    vec3 color = (diffuse + spec) * kSunColor * kSunIlluminance * NdotL * shadow;

    // Ambient: hemisphere diffuse, sky colour along the reflection for specular.
    vec3 r = reflect(-v, n);
    vec3 envSpec = r.y >= 0.0 ? skyColor(r) : kGroundBounce;
    envSpec = mix(envSpec, ambientIrradiance(r), roughness);  // rough = blurry
    color += diffuseColor * ambientIrradiance(n) + envSpec * envBRDF(f0, roughness, NdotV);

    oColor = vec4(applyFog(color, uCameraPos, vWorldPos), 1.0);
}
