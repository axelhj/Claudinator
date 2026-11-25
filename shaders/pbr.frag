#version 460 core
// Forward PBR: GGX specular + Lambert diffuse from the sun, hemisphere ambient, height fog.
// Output is linear HDR; tonemap.frag maps it to the display.
#include "common.glsl"

in vec3 vWorldPos;
in vec3 vNormal;
in vec3 vColor;
in vec2 vMaterial;

uniform vec3 uCameraPos;

out vec4 oColor;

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
    vec3 color = (diffuse + spec) * kSunColor * kSunIlluminance * NdotL;

    // Ambient: hemisphere diffuse, sky colour along the reflection for specular.
    vec3 r = reflect(-v, n);
    vec3 envSpec = r.y >= 0.0 ? skyColor(r) : kGroundBounce;
    envSpec = mix(envSpec, ambientIrradiance(r), roughness);  // rough = blurry
    color += diffuseColor * ambientIrradiance(n) + envSpec * envBRDF(f0, roughness, NdotV);

    oColor = vec4(applyFog(color, uCameraPos, vWorldPos), 1.0);
}
