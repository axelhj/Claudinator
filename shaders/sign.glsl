// Signs and registration plates (Material::Sign): a white face with a black border and a short
// black text, drawn from uv 0..1 across the face (u right, v up). windowId: the low 4 bits are
// the kind, the rest a seed (pbr.vert mixes a parked car's position in).
//   1: a registration plate, 30 x 15 cm: a digit, three letters, three digits from the seed.
const uint kSignMaterial = 27u;  // Material::Sign in src/material_id.hpp
const uint kPlateSign = 1u;

// A 3 x 5 font: 0-9, A-Z, '-', ' ' (glyph 10 + letter). Rows top first, 3 bits a row, left high.
const uint kGlyphs[38] = uint[](
    31599u, 11415u, 29671u, 29647u, 23497u, 31183u, 31215u, 29266u, 31727u, 31695u,
    11245u, 27566u, 14627u, 27502u, 31143u, 31140u, 14699u, 23533u, 29847u, 4714u,
    23469u, 18727u, 24429u, 27501u, 11114u, 27556u, 11123u, 27565u, 14478u, 29842u,
    23407u, 23402u, 23549u, 23213u, 23186u, 29351u, 448u, 0u);
const uint kGlyphDash = 36u, kGlyphSpace = 37u;

// Ink of glyph g at q (0..1 over its cell; the glyph fills the middle 3/4 of the width).
float signGlyph(uint g, vec2 q) {
    ivec2 c = ivec2(floor(vec2((q.x - 0.125) / 0.75 * 3.0, (1.0 - q.y) * 5.0)));
    if (c.x < 0 || c.x > 2 || c.y < 0 || c.y > 4) return 0.0;
    return float((kGlyphs[g] >> uint(3 * (4 - c.y) + (2 - c.x))) & 1u);
}

uint signHash(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

// The sign's albedo at uv; `size` is the face in metres (for the border and the fading).
vec3 signAlbedo(uint id, vec2 uv, vec2 size) {
    vec2 m = min(uv, 1.0 - uv) * size;  // metres in from the edge
    float border = 1.0 - step(0.007, min(m.x, m.y));
    // Text: seven cells across the middle half.
    const int kCells = 7;
    vec2 lo = vec2(0.1, 0.22), hi = vec2(0.9, 0.72);
    vec2 t = (uv - lo) / (hi - lo);
    float ink = 0.0;
    if (all(greaterThanEqual(t, vec2(0.0))) && all(lessThan(t, vec2(1.0)))) {
        int i = int(t.x * float(kCells));
        uint h = signHash((id >> 4) * 7u + uint(i));
        uint g = i == 0 || i >= 4 ? h % 10u : 10u + h % 26u;
        ink = signGlyph(g, vec2(fract(t.x * float(kCells)), t.y));
    }
    // Far away the strokes are finer than a pixel: their average instead of shimmer.
    vec2 px = fwidth(uv) * vec2(float(kCells) * 4.0 / (hi.x - lo.x), 5.0 / (hi.y - lo.y));
    ink = mix(ink, 0.35, smoothstep(0.4, 1.0, max(px.x, px.y)));
    vec3 paper = vec3(0.86, 0.87, 0.88), text = vec3(0.03, 0.04, 0.09);
    return mix(paper, text, max(ink, border));
}
