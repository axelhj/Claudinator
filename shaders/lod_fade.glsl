// Continuous opacity for incoming and outgoing geometry. Terrain uses height morphing.
uniform int uFadeMode;
uniform float uCellOpacity = 1.0;
float lodOpacity(float weight) {
    if (uFadeMode == 0) return 1.0;
    return clamp((uFadeMode == 1 || uFadeMode == 3) ? weight : 1.0 - weight, 0.0, 1.0);
}
layout(binding = 14) uniform usampler2DArray uFarTileCoverage;
uniform int uFarTileLevel = -1;
uniform ivec2 uFarTileOrigins[4];
float farTileOpacity(vec2 world, bool ground) {
    if (uFarTileLevel < 0) return 1.0;
    ivec2 size = textureSize(uFarTileCoverage, 0).xy;
    float metreSize = 2048.0, remaining = 1.0;
    int fallback = -1;
    for (int level = 0; level < 4; ++level, metreSize *= 4.0) {
        ivec2 at = ivec2(floor(world / metreSize)) - uFarTileOrigins[level];
        if (all(greaterThanEqual(at, ivec2(0))) && all(lessThan(at, size))) {
            uint weight = texelFetch(uFarTileCoverage, ivec3(at, level), 0).r;
            if (weight == 0u) continue;
            fallback = level;
            if (ground) return level == uFarTileLevel ? 1.0 : 0.0;
            float alpha = float(weight) / 255.0;
            if (level == uFarTileLevel) return remaining * alpha;
            remaining *= 1.0 - alpha;
        }
    }
    return fallback < 0 || fallback == uFarTileLevel ? remaining : 0.0;
}
