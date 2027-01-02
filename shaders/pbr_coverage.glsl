const uint kAirfieldPavement = 0x4150524eu; // gen/airfield.hpp

const uint kAirfieldGrass = 0x41505247u; // gen/hub_apron.hpp

float surfaceRank(uint salt) {
    uvec2 pixel = uvec2(gl_FragCoord.xy);
    return float(foliageHash(pixel.x ^ foliageHash(pixel.y) ^ salt) >> 8) * (1.0 / 16777216.0);
}

#ifdef PBR_GROUND_BACKUP
// Only uncovered pixels reach this path. Use the same sky, sun and
// aerial perspective as the resident ground, without material samples.
vec3 flightGround() {
    vec3 ray = vWorldPos - uCameraPos;
    float range = length(ray);
    vec3 n = normalize(vNormal);
    vec3 sun = kSunColor * (kSunIlluminance * max(0., dot(n,kSunDir)) / PI);
    vec3 albedo = mix(vColor,vec3(.69,.74,.79),.88*uWeather.x);
    vec3 lit = albedo * (skyIrradiance(n) + sun);
    float fog = fogAmount(uCameraPos,vWorldPos);
    return nightLight(mix(lit, fogRadiance(ray/max(range,.01),range), fog));
}
#endif

void applyCoverage() {
#ifdef PBR_GROUND_BACKUP
    if (uGroundBackup && vUv.y < 0.) discard;
    if (vMaterial != kGroundMaterial || texelFetch(uOccupiedDepth, ivec2(gl_FragCoord.xy), 0).r > 0.0) discard;
    // Empty depth includes sky. A coarse parent spanning a valley can be
    // above the camera during streaming, even when its fine cell is ready.
    // Preserve the fallback at distant tile seams and in retiring cells.
    vec2 sampleAt = farCoveragePosition(vWorldPos.xz, true);
    if (nearCellCoversGround(nearCellCoverage(sampleAt))) discard;
#else

    if (vMaterial == 33u && vWindowId == 1u) fragmentAlpha *= smoothstep(0.25, 1.15, vWorldPos.y);
    bool tarmac = vWindowId == kAirfieldPavement && (vMaterial == kAsphaltMaterial || vMaterial == kConcreteLayer);
    bool pavement = !tarmac && (vMaterial == kAsphaltMaterial || vMaterial == kDirtTrackMaterial);
    bool ground = vMaterial == kGroundMaterial || tarmac || vWindowId == kAirfieldGrass;
    bool surface = ground || pavement;
    vec2 sampleAt = farCoveragePosition(vWorldPos.xz, surface);
    float opacity = farTileOpacity(sampleAt + uRenderOrigin, pavement);
    if (ground && farTilePhase >= 0) {
        float incoming = farTilePhase == 0 ? opacity : 1. - opacity;
        if ((surfaceRank(71u) < incoming) != (farTilePhase == 0)) discard;
    } else fragmentAlpha *= opacity;
    fragmentPhase = uFadeMode == 5 ? vMiddlePhase : transitionPhase();
    if (ground && (uFadeMode == 2 || uFadeMode == 4)) discard;
    if (!ground) fragmentAlpha *= lodOpacity(vFade);


    if (uCellLodPair && !(vMaterial == kGroundMaterial && uTerrainMorph >= 0.)) {
        float rank = surfaceRank(0u);
        float incoming = uTransitionSide == 0 ? uCellOpacity : 1.0 - uCellOpacity;
        if ((rank < incoming) != (uTransitionSide == 0)) discard;
    } else if (ground && uFarMask.z == 0 && uFieldProxyWeight > 0.) {
        if (surfaceRank(93u) < uFieldProxyWeight && distance(uCameraPos,vWorldPos) > 160.) discard;
    } else if (!ground && !pavement) fragmentAlpha *= uCellOpacity;
    if (vMaterial == kCropMaterial && vWindowId != kAirfieldGrass)
        fragmentAlpha *= 1. - smoothstep(600., 1750., distance(uCameraPos, vWorldPos));
    if (uFarMask.z != 0) {
        // The last full-detail trees disappear by 4.2 km, but their
        // terrain cells can remain well beyond 5 km. The crowns grow
        // through that same handoff in crownScale. Masking them by the
        // resident terrain would leave an empty belt around the player.
        if (vMaterial==kLeavesMaterial && vWindowId==kForestCrowns) return;
        uint cover = nearCellCoverage(sampleAt);
        if ((cover & 256u) != 0u) {
            if (surface) {
                if (pavement || distance(uCameraPos,vWorldPos) <= 160.) {
                    if (nearCellCoversGround(cover)) discard;
                } else if (surfaceRank(93u) >= 1. - float(cover & 255u) / 255.) discard;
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
