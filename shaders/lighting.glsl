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

// Sky irradiance / pi for a surface facing n. Basis order and constants = sh::basis.
vec3 skyIrradiance(vec3 n) {
    vec3 e = uSkySH[0] * 0.282095
           + 0.488603 * (uSkySH[1] * n.y + uSkySH[2] * n.z + uSkySH[3] * n.x)
           + 1.092548 * (uSkySH[4] * n.x * n.y + uSkySH[5] * n.y * n.z + uSkySH[7] * n.x * n.z)
           + 0.315392 * uSkySH[6] * (3.0 * n.z * n.z - 1.0)
           + 0.546274 * uSkySH[8] * (n.x * n.x - n.y * n.y);
    return max(e, vec3(0.0));
}

