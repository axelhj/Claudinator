layout(location = 10) in float vTerrainDelta;
float sampleCascade(int i, vec3 pos, vec3 n) {
    // The shadow maps refresh independently. Interpolating the same packed
    // parent displacement as the vertex shader lets each tap follow the
    // caster height at that map's timestamp, including the cascade overlap.
    if (uTerrainMorph >= 0.) pos.y += vTerrainDelta * uTerrainShadowDelta[i];
    vec3 p = (uShadowMatrix[i] * vec4(pos + n * (1.5 * uShadowTexel[i]), 1.0)).xyz;
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0).xy);
    float lit = 0.0;
    for (int y = -1; y <= 1; y += 2)
        for (int x = -1; x <= 1; x += 2) {
            vec2 uv = p.xy + vec2(x, y) * (0.75 * texel);
#ifdef PBR_VULKAN_CASCADES
            if (any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1))) || p.z <= 0.0 || p.z >= 1.0)
                lit += 1.0;
            else {
                float stored = i == 0 ? texture(uShadowMap, vec3(uv, p.z)) :
                                        texture(uShadowMapFar, vec3(uv, p.z));
                float opacity = i == 0 ? texture(uShadowOpacity, uv).r :
                                         texture(uShadowOpacityFar, uv).r;
                lit += mix(1.0, stored, opacity);
            }
#else
            float opacity = texture(uShadowOpacity, vec3(uv, float(i))).r;
            lit += mix(1.0, texture(uShadowMap, vec4(uv, float(i), p.z)), opacity);
#endif
        }
    return lit * 0.25;
}
float sunShadow(vec3 pos, vec3 n) {
    float depth = dot(pos - uCameraPos, uCameraForward);
    // Shadow cascades contain the incoming grid, while the previous mesh
    // remains visible during the dissolve. Allow for their height difference
    // on distant slopes. Leave the stable mesh and level streets unchanged.
    if (vMaterial == 0u && uCellLodPair && uTransitionSide == 1 && uTerrainMorph < 0.) {
        float slope = 1.0 - smoothstep(.75,.99,n.y);
        float slack = min(7.,max(0.,depth-28.)*.035) * slope;
        pos += kSunDir * slack;
    }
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
