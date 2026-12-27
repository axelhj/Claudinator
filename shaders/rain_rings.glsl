// One expanding ripple per wet patch. Each ring dies before reaching its
// cell edge. World anchoring keeps it still while the render origin moves.
vec2 rainSlope(vec2 world, float footprint, float time) {
    if (uWeather.y <= .001 || footprint >= .09) return vec2(0.);
    vec2 grid = world * 1.65;
    uvec2 cell = uvec2(ivec2(floor(grid)));
    uint h = cell.x * 0x8da6b343u ^ cell.y * 0xd8163841u;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h ^= h >> 15;
    vec2 shift = vec2(uvec2(h, h >> 8) & 255u) * (.31 / 255.) - .155;
    vec2 d = fract(grid) - .5 - shift;
    float r = length(d);
    float phase = fract(time * 1.74 + float(h >> 16) / 65536.);
    float x = r - .34 * phase;
    float fade = (1. - smoothstep(.024, .09, footprint)) * (1. - smoothstep(.12, .91, phase));
    float wave = (1. - smoothstep(.01,.085,abs(x))) * sin(65. * x);
    return d * (wave * fade * uWeather.y / max(.035, r));
}
