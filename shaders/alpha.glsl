// Leaf masks and transition opacity are independent. Each representation resolves depth first.
layout(binding = 11) uniform sampler2D uOccupiedDepth;
uniform bool uAlphaPass = false;
uniform int uAlphaPhase = 0;
float fragmentAlpha = 1.0;
int fragmentPhase = 0;
int transitionPhase() {
    if (farTilePhase >= 0) return farTilePhase;
    if (uFadeMode == 2 || uFadeMode == 4) return 1;
    return uFadeMode == 0 && uTransitionSide >= 0 ? uTransitionSide : 0;
}
flat in uint vTransitionId;
layout(location = 1) out uint oIdentity;
void alphaPartition() {
    fragmentAlpha = clamp(fragmentAlpha, 0.0, 1.0);
    if (fragmentAlpha <= 0.001 || (uAlphaPass ? fragmentAlpha >= 0.999 : fragmentAlpha < 0.999)) discard;
    if (uAlphaPass && (fragmentPhase != uAlphaPhase ||
        gl_FragCoord.z < texelFetch(uOccupiedDepth, ivec2(gl_FragCoord.xy), 0).r)) discard;
}
void alphaOutput() {
    alphaPartition();
    if (uAlphaPass) {
        oColor = vec4(oColor.rgb * fragmentAlpha, fragmentAlpha);
        // Mesh LODs share world-cell identity; plant LODs share instance identity.
        uvec2 cell = uvec2(ivec2(floor((vWorldPos.xz + uRenderOrigin) / 256.0)));
        uint meshId = foliageHash(cell.x ^ foliageHash(cell.y)) | 0x80000001u;
        oIdentity = vTransitionId != 0u ? vTransitionId : meshId;
    }
}
