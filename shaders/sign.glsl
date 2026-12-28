                                                                                               
                                                                                               
                                                                         
                                                                                             
                                                                                    
                                        
const uint kSignMaterial = 27u;                                          
const uint kPlateSign = 1u;

                                                                                                 
const uint kGlyphs[38] = uint[](
    31599u, 11415u, 29671u, 29647u, 23497u, 31183u, 31215u, 29266u, 31727u, 31695u,
    11245u, 27566u, 14627u, 27502u, 31143u, 31140u, 14699u, 23533u, 29847u, 4714u,
    23469u, 18727u, 24429u, 27501u, 11114u, 27556u, 11123u, 27565u, 14478u, 29842u,
    23407u, 23402u, 23549u, 23213u, 23186u, 29351u, 448u, 0u);
const uint kGlyphDash = 36u, kGlyphSpace = 37u;

                                                                                         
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

                                                                                               
                                                                                                            
const uint kTextSign = 2u, kSymbolSign = 3u;
const int kTextSigns = 10;
const uint kSignGlyphs[240] = uint[](
    28u, 25u, 14u, 14u, 13u, 37u, 37u, 37u, 21u, 18u, 22u, 18u, 29u, 37u, 37u, 37u, 2u, 5u, 37u, 37u, 37u, 37u, 37u, 37u,
    28u, 25u, 14u, 14u, 13u, 37u, 37u, 37u, 21u, 18u, 22u, 18u, 29u, 37u, 37u, 37u, 3u, 5u, 37u, 37u, 37u, 37u, 37u, 37u,
    24u, 23u, 14u, 37u, 37u, 37u, 37u, 37u, 32u, 10u, 34u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u,
    23u, 24u, 37u, 37u, 37u, 37u, 37u, 37u, 25u, 10u, 27u, 20u, 18u, 23u, 16u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u,
    28u, 21u, 24u, 32u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u,
    28u, 12u, 17u, 24u, 24u, 21u, 37u, 37u, 35u, 24u, 23u, 14u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u,
    34u, 18u, 14u, 21u, 13u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u,
    13u, 14u, 10u, 13u, 37u, 37u, 37u, 37u, 14u, 23u, 13u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u,
    20u, 14u, 14u, 25u, 37u, 37u, 37u, 37u, 27u, 18u, 16u, 17u, 29u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u,
    23u, 24u, 37u, 37u, 37u, 37u, 37u, 37u, 30u, 37u, 29u, 30u, 27u, 23u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u, 37u);
const uint kSignLineCm[30] = uint[](
    11u, 11u, 24u, 11u, 11u, 24u, 15u, 15u, 0u, 13u, 8u, 0u, 15u, 0u, 0u,
    10u, 11u, 0u, 12u, 0u, 0u, 15u, 15u, 0u, 13u, 12u, 0u, 13u, 10u, 0u);

                                                   
float glyphInk(uint g, vec2 q) {
    ivec2 c = ivec2(floor(vec2(q.x * 3.0, (1.0 - q.y) * 5.0)));
    if (c.x < 0 || c.x > 2 || c.y < 0 || c.y > 4) return 0.0;
    return float((kGlyphs[g] >> uint(3 * (4 - c.y) + (2 - c.x))) & 1u);
}

                                                                                              
                                                
float signText(int t, vec2 m, vec2 size, out float fine) {
    float total = 0.0, lines = 0.0;
    fine = 1.0;
    for (int i = 0; i < 3; ++i) {
        float h = float(kSignLineCm[t * 3 + i]) * 0.01;
        if (h > 0.0) total += h, lines += 1.0, fine = min(fine, h / 5.0);
    }
    float gap = 0.04, top = size.y * 0.5 + (total + gap * (lines - 1.0)) * 0.5;
    for (int i = 0; i < 3; ++i) {
        float h = float(kSignLineCm[t * 3 + i]) * 0.01;
        if (h <= 0.0) continue;
        if (m.y <= top && m.y > top - h) {
            int n = 0;
            for (int k = 0; k < 8; ++k)
                if (kSignGlyphs[(t * 3 + i) * 8 + k] != kGlyphSpace) n = k + 1;
            float cell = h * 0.8, x0 = (size.x - (float(n) * cell - h * 0.2)) * 0.5;
            float x = (m.x - x0) / cell;
            int k = int(floor(x));
            if (k < 0 || k >= n) return 0.0;
            float u = fract(x) * cell / (h * 0.6);
            if (u > 1.0) return 0.0;
            return glyphInk(kSignGlyphs[(t * 3 + i) * 8 + k], vec2(u, (m.y - (top - h)) / h));
        }
        top -= h + gap;
    }
    return 0.0;
}

                                                                                                
float signSymbol(uint s, vec2 uv) {
    vec2 p = uv * 2.0 - 1.0;
    if (s == 1u) p = vec2(p.y, -p.x);                                   
    if (s == 2u) p = vec2(-p.y, p.x);              
    if (s <= 2u) {
        float shaft = step(abs(p.x), 0.11) * step(-0.62, p.y) * step(p.y, 0.2);
        float head = step(0.15, p.y) * step(abs(p.x), (0.66 - p.y) * 0.95);
        return max(shaft, head);
    }
    if (s == 3u) {                                
        float a = abs(p.x + 0.25 - (0.5 - abs(p.y) * 0.9)) , b = abs(p.x - 0.25 - (0.5 - abs(p.y) * 0.9));
        return step(abs(p.y), 0.55) * max(step(a, 0.11), step(b, 0.11));
    }
    float r = length(p);                        
    return step(r, 0.68) * max(step(0.53, r), step(abs(p.x + p.y) * 0.7071, 0.09));
}

vec2 signSize(uint kind) {
    return kind == kPlateSign ? vec2(0.305, 0.152) : kind == kTextSign ? vec2(0.6, 0.75) : vec2(0.6);
}

                                                          
vec3 plateAlbedo(uint id, vec2 uv, vec2 size) {
    vec2 m = min(uv, 1.0 - uv) * size;                            
    float border = 1.0 - step(0.007, min(m.x, m.y));
                                                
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
                                                                                     
    vec2 px = fwidth(uv) * vec2(float(kCells) * 4.0 / (hi.x - lo.x), 5.0 / (hi.y - lo.y));
    ink = mix(ink, 0.35, smoothstep(0.4, 1.0, max(px.x, px.y)));
    vec3 paper = vec3(0.86, 0.87, 0.88), text = vec3(0.03, 0.04, 0.09);
    return mix(paper, text, max(ink, border));
}

                                                                                            
                                                                                               
                                                                                 
const uint kShopSign = 4u;
const uint kShopNames[256] = uint[](
    12u, 10u, 15u, 14u, 37u, 37u, 37u, 37u, 11u, 10u, 20u, 14u, 27u, 34u, 37u, 37u, 11u, 24u, 24u, 20u, 28u, 37u, 37u, 37u,
    13u, 18u, 23u, 14u, 27u, 37u, 37u, 37u, 25u, 17u, 10u, 27u, 22u, 10u, 12u, 34u, 11u, 10u, 27u, 11u, 14u, 27u, 37u, 37u,
    13u, 14u, 21u, 18u, 37u, 37u, 37u, 37u, 17u, 10u, 27u, 13u, 32u, 10u, 27u, 14u, 15u, 21u, 24u, 32u, 14u, 27u, 28u, 37u,
    25u, 18u, 35u, 35u, 10u, 37u, 37u, 37u, 22u, 10u, 27u, 20u, 14u, 29u, 37u, 37u, 29u, 10u, 18u, 21u, 24u, 27u, 37u, 37u,
    11u, 10u, 27u, 37u, 37u, 37u, 37u, 37u, 16u, 27u, 24u, 12u, 14u, 27u, 34u, 37u, 28u, 17u, 24u, 14u, 28u, 37u, 37u, 37u,
    11u, 10u, 23u, 20u, 37u, 37u, 37u, 37u,

    17u, 24u, 27u, 23u, 24u, 37u, 37u, 37u,
    29u, 10u, 25u, 10u, 28u, 37u, 37u, 37u,
    21u, 18u, 11u, 27u, 24u, 28u, 37u, 37u,
    11u, 24u, 13u, 14u, 16u, 10u, 37u, 37u,
    15u, 10u, 27u, 22u, 10u, 12u, 18u, 10u,
    22u, 24u, 13u, 10u, 37u, 37u, 37u, 37u,
    17u, 14u, 21u, 10u, 13u, 24u, 28u, 37u,
    10u, 12u, 14u, 18u, 29u, 14u, 28u, 37u,
    15u, 21u, 24u, 27u, 14u, 28u, 37u, 37u,
    25u, 18u, 35u, 35u, 10u, 37u, 37u, 37u,
    22u, 14u, 27u, 12u, 10u, 13u, 24u, 37u,
    28u, 10u, 28u, 29u, 27u, 14u, 37u, 37u,
    11u, 10u, 27u, 37u, 37u, 37u, 37u, 37u,
    15u, 27u, 30u, 29u, 10u, 28u, 37u, 37u,
    35u, 10u, 25u, 10u, 29u, 24u, 28u, 37u,
    11u, 10u, 23u, 12u, 24u, 37u, 37u, 37u);

// Stroke paths for painted shop lettering. Each byte gives X,Y in hexadecimal
// on an 8 by 12 grid. 00 lifts the brush and 00 00 ends the path.
const uvec4 kShopStrokes[26] = uvec4[](
    uvec4(0x114B7100u, 0x25650000u, 0u, 0u), // A
    uvec4(0x111B5B7Au, 0x78561600u, 0x56757351u, 0x11000000u), // B
    uvec4(0x795B3B19u, 0x13315173u, 0u, 0u), // C
    uvec4(0x111B5B79u, 0x73511100u, 0u, 0u), // D
    uvec4(0x7B1B1171u, 0x00166600u, 0u, 0u), // E
    uvec4(0x7B1B1100u, 0x16660000u, 0u, 0u), // F
    uvec4(0x795B3B19u, 0x13315173u, 0x76460000u, 0u), // G
    uvec4(0x111B0016u, 0x7600717Bu, 0u, 0u), // H
    uvec4(0x2B6B004Bu, 0x41002161u, 0u, 0u), // I
    uvec4(0x2B7B7351u, 0x31130000u, 0u, 0u), // J
    uvec4(0x111B007Bu, 0x16003771u, 0u, 0u), // K
    uvec4(0x1B117100u, 0u, 0u, 0u), // L
    uvec4(0x111B457Bu, 0x71000000u, 0u, 0u), // M
    uvec4(0x111B717Bu, 0u, 0u, 0u), // N
    uvec4(0x19133151u, 0x73795B3Bu, 0x19000000u, 0u), // O
    uvec4(0x111B5B79u, 0x78561600u, 0u, 0u), // P
    uvec4(0x19133151u, 0x73795B3Bu, 0x19004471u, 0u), // Q
    uvec4(0x111B5B79u, 0x78561600u, 0x46710000u, 0u), // R
    uvec4(0x795B3B19u, 0x18365675u, 0x73513113u, 0u), // S
    uvec4(0x1B7B004Bu, 0x41000000u, 0u, 0u), // T
    uvec4(0x1B133151u, 0x737B0000u, 0u, 0u), // U
    uvec4(0x1B417B00u, 0u, 0u, 0u), // V
    uvec4(0x1B114771u, 0x7B000000u, 0u, 0u), // W
    uvec4(0x1B710011u, 0x7B000000u, 0u, 0u), // X
    uvec4(0x1B467B00u, 0x46410000u, 0u, 0u), // Y
    uvec4(0x1B7B1171u, 0u, 0u, 0u)); // Z

float shopLetter(uint glyph, vec2 p, float aa) {
    if (glyph < 10u || glyph > 35u) return 0.0;
    uvec4 path = kShopStrokes[glyph - 10u];
    float distance2 = 100.0;
    vec2 a = vec2(0.0);
    bool drawing = false;
    for (int j = 0; j < 16; ++j) {
        uint point = (path[j / 4] >> (24 - 8 * (j % 4))) & 255u;
        if (point == 0u) {
            if (!drawing) break;
            drawing = false;
            continue;
        }
        vec2 b = vec2(point >> 4u, point & 15u);
        if (drawing) {
            vec2 line = b - a;
            float t = clamp(dot(p - a, line) / dot(line, line), 0.0, 1.0);
            vec2 d = p - a - t * line;
            distance2 = min(distance2, dot(d, d));
        }
        a = b;
        drawing = true;
    }
    return 1.0 - smoothstep(.8 - aa, .8 + aa, sqrt(distance2));
}

vec3 shopAlbedo(uint id, vec2 m, vec3 board) {
    float w = float((id >> 4) & 255u) * .1;
    uint name = (id >> 12) & 31u;
    int n = 0;
    for (int k = 0; k < 8; ++k)
        if (kShopNames[name * 8u + uint(k)] != kGlyphSpace) n = k + 1;
    vec2 p = m - vec2(.5 * w, .3);
    vec2 px = fwidth(m);
    float aa = max(.0001, .6 * max(px.x, px.y));
    float unit = clamp((w - .32) / (10.0 * float(n)), .01, .031);
    float x = p.x / (10.0 * unit) + .5 * float(n);
    float softness = aa / unit;
    float ink = 0.0;
    if (x >= 0.0 && x < float(n) && abs(p.y) < unit * 7.0) {
        uint glyph = kShopNames[name * 8u + uint(x)];
        vec2 q = vec2(10.0 * fract(x) - 1.0, p.y / unit + 6.0);
        if (softness < 2.0) ink = shopLetter(glyph, q, softness);
        ink = mix(ink, .31, smoothstep(.8, 2.0, softness));
    }
    // A gilt keyline and paired, tapered rules frame short names.
    float gap = abs(p.x) - (unit * float(n) * 5.0 + .14);
    float edge = min(.5 * w - abs(p.x), .3 - abs(p.y));
    float line = max(abs(p.y) - .013, -gap - abs(p.y));
    line = max(line, .16 + abs(p.y) - edge);
    float gilt = 1.0 - smoothstep(-aa, aa, min(line, abs(edge - .033) - .012));
    gilt *= 1.0 - smoothstep(.015, .07, aa);
    vec3 paint = mix(board * (1.0 + p.y * .38), vec3(.99, .92, .74), ink);
    return mix(paint, vec3(.83, .59, .25), gilt);
}

vec3 signAlbedo(uint id, vec2 uv, vec3 color) {
    uint kind = id & 15u;
    if (kind == kShopSign) return shopAlbedo(id, uv, color);
    vec2 size = signSize(kind);
    if (kind == kPlateSign) return plateAlbedo(id, uv, size);
    vec2 m = uv * size, e = min(m, size - m);
    float d = min(e.x, e.y);
    float ink = step(0.014, d) * (1.0 - step(0.034, d));                            
    float fine = 0.05;
    uint seed = signHash(id >> 4);
    if (kind == kTextSign) ink = max(ink, signText(int(seed % uint(kTextSigns)), m, size, fine));
    else ink = max(ink, signSymbol(seed % 5u, uv));
    vec2 px = fwidth(m) / fine;
    ink = mix(ink, 0.3, smoothstep(0.5, 1.2, max(px.x, px.y)));
    return mix(vec3(0.88, 0.89, 0.9), vec3(0.02), ink);
}
