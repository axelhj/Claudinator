void applyCoverage() {
#ifdef PBR_GROUND_BACKUP
    if (vMaterial != kGroundMaterial || texelFetch(uOccupiedDepth, ivec2(gl_FragCoord.xy), 0).r > 0.0) discard;
    // Empty depth includes sky. A coarse parent spanning a valley can be
    // above the camera during streaming, even when its fine cell is ready.
    // Preserve the fallback at distant tile seams and in retiring cells.
    vec2 sampleAt = farCoveragePosition(vWorldPos.xz, true);
    if (nearCellCoversGround(nearCellCoverage(sampleAt))) discard;
#else

    if (vMaterial == 33u && vWindowId == 1u) fragmentAlpha *= smoothstep(0.25, 1.15, vWorldPos.y);
    bool pavement = vMaterial == kAsphaltMaterial || vMaterial == kDirtTrackMaterial;


    bool surface = vMaterial == kGroundMaterial || pavement;
    vec2 sampleAt = farCoveragePosition(vWorldPos.xz, surface);
    fragmentAlpha *= farTileOpacity(sampleAt + uRenderOrigin, surface);
    fragmentPhase = uFadeMode == 5 ? vMiddlePhase : transitionPhase();
    bool ground = vMaterial == kGroundMaterial;
    if (ground && (uFadeMode == 2 || uFadeMode == 4)) discard;
    if (!ground) fragmentAlpha *= lodOpacity(vFade);


    if (uCellLodPair) {
        uvec2 pixel = uvec2(gl_FragCoord.xy);
        float rank = float(foliageHash(pixel.x ^ foliageHash(pixel.y)) >> 8) * (1.0 / 16777216.0);
        float incoming = uTransitionSide == 0 ? uCellOpacity : 1.0 - uCellOpacity;
        if ((rank < incoming) != (uTransitionSide == 0)) discard;
    } else if (!ground) {
        if (!pavement) fragmentAlpha *= uCellOpacity;
    }
    if (uFarMask.z != 0) {
        uint cover = nearCellCoverage(sampleAt);
        if ((cover & 256u) != 0u) {
            if (surface) {
                if (nearCellCoversGround(cover)) discard;
            } else {
                bool retiring = (cover & 1024u) != 0u;
                cover &= 255u;
                fragmentAlpha *= 1.0 - float(cover) / 255.0;
                if (cover != 255u) {
                    if (retiring) fragmentPhase = farTilePhase == 1 ? 2 : 0;
                    else fragmentPhase = 1 + max(farTilePhase, 0);
                }
            }
        }
    }
#endif
}
