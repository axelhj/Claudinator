// Leaf masks and transition opacity are independent. Each representation resolves depth first.
#if defined(PBR_ALPHA_TARGET) || defined(PBR_GROUND_BACKUP)
layout(binding = 11) uniform sampler2D uOccupiedDepth;
#endif
float fragmentAlpha = 1.0;
int fragmentPhase = 0;
const int kCabinGlassPhase = 3;
int transitionPhase() {
    if (farTilePhase >= 0) return farTilePhase;
    if (uFadeMode == 2 || uFadeMode == 4) return 1;
    return uFadeMode == 0 && uTransitionSide >= 0 ? uTransitionSide : 0;
}
layout(location = 8) flat in uint vTransitionId;
#if defined(PBR_ALPHA_TARGET)
layout(location = 1) out uint oIdentity;
#endif
void alphaPartition() {
    fragmentAlpha = clamp(fragmentAlpha, 0.0, 1.0);
#ifdef PBR_ALPHA_TARGET
    if (fragmentAlpha <= 0.001 || (uAlphaPass ? fragmentAlpha >= 0.999 : fragmentAlpha < 0.999)) discard;
    if (uAlphaPass && (fragmentPhase != uAlphaPhase ||
        gl_FragCoord.z < texelFetch(uOccupiedDepth, ivec2(gl_FragCoord.xy), 0).r)) discard;
#else
    if (fragmentAlpha < 0.999) discard;
#endif
}
void alphaOutput() {
    alphaPartition();
    #if defined(PBR_ALPHA_TARGET)
    if (uAlphaPass) {
        oColor = vec4(oColor.rgb * fragmentAlpha, fragmentAlpha);
        // Mesh LODs share world-cell identity; plant LODs share instance identity.
        uvec2 cell = uvec2(ivec2(floor((vWorldPos.xz + uRenderOrigin) / 256.0)));
        uint meshId = foliageHash(cell.x ^ foliageHash(cell.y)) | 0x80000001u;
        oIdentity = fragmentPhase == kCabinGlassPhase ? 0x80000000u : (vTransitionId != 0u ? vTransitionId : meshId);
    }
    #endif
}
