// Continuous opacity for incoming and outgoing geometry. Terrain uses height morphing.
uniform int uFadeMode;
uniform float uCellOpacity = 1.0;
uniform int uTransitionSide = -1;
int farTilePhase = -1;
float lodOpacity(float weight) {
    if (uFadeMode == 0) return 1.0;
    return clamp((uFadeMode == 1 || uFadeMode == 3 || uFadeMode == 5) ? weight : 1.0 - weight, 0.0, 1.0);
}
layout(binding = 14) uniform usampler2DArray uFarTileCoverage;
uniform int uFarTileLevel = -1;
uniform float uFarOpacity = 1.0;
uniform ivec2 uFarTileOrigins[4];
float farTileOpacity(vec2 world, bool ground) {
    if (uFarTileLevel < 0) return ground ? 1.0 : uFarOpacity;
    ivec2 size = textureSize(uFarTileCoverage, 0).xy;
    float metreSize = 2048.0, incoming = 1.0;
    int first = -1, base = -1;
    for (int level = 0; level < 4; ++level, metreSize *= 4.0) {
        ivec2 at = ivec2(floor(world / metreSize)) - uFarTileOrigins[level];
        if (all(greaterThanEqual(at, ivec2(0))) && all(lessThan(at, size))) {
            uint weight = texelFetch(uFarTileCoverage, ivec3(at, level), 0).r;
            if (weight == 0u) continue;
            if (first < 0) first = level, incoming = float(weight) / 255.0;
            base = level;
        }
    }
    if (first < 0) return 1.0;
    if (ground) return uFarTileLevel == first ? 1.0 : 0.0;
    // Resolve one replacement pair even if intermediate ancestors are still streaming.
    if (first == base) return uFarTileLevel == first ? 1.0 : 0.0;
    farTilePhase = uFarTileLevel == first ? 0 : 1;
    return uFarTileLevel == first ? incoming : uFarTileLevel == base ? 1.0 - incoming : 0.0;
}
