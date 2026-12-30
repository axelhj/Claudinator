float hash2(ivec2 c) {
    uint h = uint(c.x) * 0x8da6b343u ^ uint(c.y) * 0xd8163841u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return float(h) / 4294967296.0;
}

// Value and analytic spatial derivatives in lattice units. Sampling
// through the same four corners prevents a moving checkerboard at sea.
vec3 anchoredField(vec2 local, int numerator, int denominator) {
    ivec2 scaled = ivec2(uRenderOrigin) * numerator;
    ivec2 base = scaled / denominator;
    vec2 p = (vec2(scaled-base*denominator) + local*float(numerator))/float(denominator);
    vec2 f = fract(p);
    ivec2 i = base + ivec2(floor(p));
    vec2 derivative = 6. * f * (1. - f);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash2(i), b = hash2(i + ivec2(1, 0));
    float c = hash2(i + ivec2(0, 1)), d = hash2(i + ivec2(1, 1));
    vec2 slope = derivative * vec2(mix(b-a, d-c, f.y), mix(c-a, d-b, f.x));
    return vec3(mix(mix(a, b, f.x), mix(c, d, f.x), f.y), slope);
}

float anchoredNoise(vec2 local, int numerator, int denominator) {
    return anchoredField(local, numerator, denominator).x;
}
