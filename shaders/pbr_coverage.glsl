void applyCoverage() {
#ifdef PBR_GROUND_BACKUP
    if (vMaterial != kGroundMaterial || texelFetch(uOccupiedDepth, ivec2(gl_FragCoord.xy), 0).r > 0.0) discard;
#else
    vec2 sampleAt = vWorldPos.xz;
    if (uFarMask.z > 0 && vMaterial == kGroundMaterial) {
        float side = 2048.0 * exp2(2.0 * float(uFarMask.z - 1));
        sampleAt = clamp(sampleAt, uOffset.xz + 0.125, uOffset.xz + side - 0.125);
    }
    fragmentAlpha *= farTileOpacity(sampleAt + uRenderOrigin, vMaterial == kGroundMaterial);
    fragmentPhase = uFadeMode == 5 ? vMiddlePhase : transitionPhase();
    if (vMaterial == kGroundMaterial) {
        if (uFadeMode == 2 || uFadeMode == 4) discard;
    } else {
        fragmentAlpha *= lodOpacity(vFade);
        // The distant road is draped on a different terrain mesh and can be behind the
        // new ground before its fade has finished. Keep the resident pavement solid.
        bool pavement = vMaterial == kAsphaltMaterial || vMaterial == kDirtTrackMaterial;
        if (pavement && uTransitionSide >= 0) {
            if (uCellLodPair && uTransitionSide == 1) discard;
        } else if (uCellLodPair) {
            uvec2 pixel = uvec2(gl_FragCoord.xy);
            float rank = float(foliageHash(pixel.x ^ foliageHash(pixel.y)) >> 8) * (1.0 / 16777216.0);
            float incoming = uTransitionSide == 0 ? uCellOpacity : 1.0 - uCellOpacity;
            if ((rank < incoming) != (uTransitionSide == 0)) discard;
        } else fragmentAlpha *= uCellOpacity;
    }
    if (uFarMask.z != 0) {
        ivec2 c = ivec2(floor(sampleAt / 256.0)) - uFarMask.xy;
        if (all(greaterThanEqual(c, ivec2(0))) && all(lessThan(c, textureSize(uFarCells, 0)))) {
            uint cover = texelFetch(uFarCells, c, 0).r;
            if ((cover & 256u) != 0u) {
                if (vMaterial == kGroundMaterial) {
                    if ((cover & 512u) != 0u) discard;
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
    }
#endif
}
