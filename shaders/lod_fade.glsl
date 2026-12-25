// Continuous opacity for incoming and outgoing geometry. Terrain uses height morphing.
int farTilePhase = -1;
float lodOpacity(float weight) {
    if (uFadeMode == 0) return 1.0;
    return clamp((uFadeMode == 1 || uFadeMode == 3 || uFadeMode == 5) ? weight : 1.0 - weight, 0.0, 1.0);
}
layout(binding = 12) uniform usampler2D uFarCells;
layout(binding = 14) uniform usampler2DArray uFarTileCoverage;

vec2 farCoveragePosition(vec2 local, bool ground) {
    if (uFarMask.z <= 0 || !ground) return local;
    // Keep terrain skirts inside the tile they belong to when sampling coverage.
    float side = 2048.0 * exp2(2.0 * float(uFarMask.z - 1));
    return clamp(local, uOffset.xz + 0.125, uOffset.xz + side - 0.125);
}

uint nearCellCoverage(vec2 local) {
    ivec2 at = ivec2(floor(local / 256.0)) - uFarMask.xy;
    if (any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, textureSize(uFarCells, 0)))) return 0u;
    return texelFetch(uFarCells, at, 0).r;
}

bool nearCellCoversGround(uint coverage) {
    return (coverage & 768u) == 768u;
}

float farTileOpacity(vec2 world, bool ground) {
    if (uFarTileLevel < 0) return ground ? 1.0 : uFarOpacity;
    ivec2 size = textureSize(uFarTileCoverage, 0).xy;
    float metreSize = 2048.0, incoming = 1.0;
    int first = -1, base = -1, readyAncestor = -1;
    for (int level = 0; level < 4; ++level, metreSize *= 4.0) {
        ivec2 at = ivec2(floor(world / metreSize)) - uFarTileOrigins[level];
        if (all(greaterThanEqual(at, ivec2(0))) && all(lessThan(at, size))) {
            uint weight = texelFetch(uFarTileCoverage, ivec3(at, level), 0).r;
            if (weight == 0u) continue;
            if (ground) return uFarTileLevel == level ? 1.0 : 0.0;
            if (first < 0) first = level, incoming = float(weight) / 255.0;
            else if (readyAncestor < 0 && weight == 255u) readyAncestor = level;
            base = level;
        }
    }
    if (first < 0) return 1.0;
    // Keep the closest complete ancestor until the incoming tile fully covers it.
    if (readyAncestor >= 0) base = readyAncestor;
    if (first == base) return uFarTileLevel == first ? 1.0 : 0.0;
    farTilePhase = uFarTileLevel == first ? 0 : 1;
    return uFarTileLevel == first ? incoming : uFarTileLevel == base ? 1.0 - incoming : 0.0;
}
