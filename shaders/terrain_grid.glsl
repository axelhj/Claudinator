// Keep the coarse cell address exact even at the edge of a chart. A
// float world position can advance a metre at a time there. Only the
// small remainder and camera-relative offset participate in derivatives.
// The two rotation coefficients and denominator encode the original
// texture scale. Their largest sum, 133, fits the signed chart range.
struct GroundGrid {
    ivec2 origin;
    vec2 uv;
};

GroundGrid groundGrid(ivec2 anchor, vec2 local, ivec2 axis, int denominator) {
    ivec2 numerator = axis * anchor.x + ivec2(-axis.y, axis.x) * anchor.y;
    ivec2 coarse = numerator / denominator;
    vec2 remainder = vec2(numerator - coarse * denominator);
    mat2 rotation = mat2(vec2(axis), vec2(-axis.y, axis.x));
    return GroundGrid(coarse, (remainder + rotation * local) / float(denominator));
}

GroundGrid groundGrid(vec2 local, ivec2 axis, int denominator) {
    return groundGrid(ivec2(round(uRenderOrigin)),local,axis,denominator);
}

float terrainNoiseAt(ivec2 origin, vec2 p) {
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    ivec2 c = origin + ivec2(floor(p));
    float a = terrainHash(c), b = terrainHash(c + ivec2(1, 0));
    float d = terrainHash(c + ivec2(0, 1)), e = terrainHash(c + ivec2(1, 1));
    return mix(mix(a, b, f.x), mix(d, e, f.x), f.y);
}

float groundNoise(vec2 p, ivec2 axis, int denominator, vec2 offset, float footprint) {
    if (footprint >= 1.0) return 0.5;
    GroundGrid g = groundGrid(p, axis, denominator);
    return mix(terrainNoiseAt(g.origin, g.uv + offset), 0.5, smoothstep(0.25, 1.0, footprint));
}

float terrainNoise(vec2 p) {
    return terrainNoiseAt(ivec2(0), p);
}

float terrainNoise(vec2 p, float footprint) {
    if (footprint >= 1.0) return 0.5;
    return mix(terrainNoise(p), 0.5, smoothstep(0.25, 1.0, footprint));
}
