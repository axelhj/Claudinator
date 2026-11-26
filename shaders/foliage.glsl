// Cut-out foliage cards (src/gen/plant_parts.hpp): Material::Leaves faces whose windowId
// carries the pattern (bits 0..3, plant::Pattern) and a per-card seed (bits 8..27); uv runs
// 0..1 across the card. foliageLeaf returns 0 where the card is empty, else a brightness for
// the leaf there. Where leaves get smaller than a pixel or two the pattern turns into a dither
// of its coverage, so distant crowns neither shimmer nor thin out.

const uint kLeavesMaterial = 16u;  // Material::Leaves in src/material_id.hpp

uint foliageHash(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
float foliageRand(uint h, uint salt) { return float(foliageHash(h ^ (salt * 0x9e3779b9u))) / 4294967296.0; }
float foliageDither() {  // interleaved gradient noise
    return fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
}

// Leaves scattered in a disc: `cells` x `cells` jittered cells, `per` pointed leaves in each,
// `len` long and `wide` wide (in cells); `cover` = their mean coverage, used far away.
float leafCard(uint seed, vec2 uv, float pixel, float cells, float len, float wide, uint per,
               float cover) {
    vec2 p = uv * 2.0 - 1.0;
    float disc = 1.0 - smoothstep(0.75, 1.0, length(p));
    float far = smoothstep(0.35, 0.7, pixel * cells / len * 0.62);  // a leaf a pixel or two long
    if (far >= 1.0) return foliageDither() < cover * disc ? 1.0 : 0.0;
    vec2 q = uv * cells, base = floor(q);
    float shade = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
            for (uint k = 0u; k < per; ++k) {
                vec2 c = base + vec2(i, j);
                uint h = foliageHash(seed * 4u + k + foliageHash(uint(c.x + 64.0) * 131u + uint(c.y + 64.0)));
                vec2 centre = c + vec2(foliageRand(h, 1u), foliageRand(h, 2u));
                if (length(centre / cells * 2.0 - 1.0) > 0.88) continue;
                float a = foliageRand(h, 3u) * 6.2831853;
                vec2 d = mat2(cos(a), -sin(a), sin(a), cos(a)) * (q - centre);
                float x = d.x / len;
                if (abs(x) < 1.0 && abs(d.y) < wide * (1.0 - x * x)) {
                    float rib = smoothstep(0.0, 0.04, abs(d.y));  // midrib a little darker
                    shade = max(shade, (0.7 + 0.55 * foliageRand(h, 4u)) * (0.85 + 0.15 * rib));
                }
            }
    if (far > 0.0 && foliageDither() < far) return foliageDither() < cover * disc ? 1.0 : 0.0;
    return shade;
}

// Palm frond: uv.x from the stalk (0) to the tip (1), uv.y across with the midrib at 0.5.
// Leaflets sweep forward off the rib, longest mid-frond.
float frondCard(vec2 uv, float pixel) {
    float s = abs(uv.y - 0.5) * 2.0;  // 0 on the rib, 1 at the edge
    float reach = pow(sin(3.14159 * clamp(uv.x * 1.1, 0.0, 1.0)), 0.6);
    if (s > reach) return 0.0;
    if (s < 0.05) return 0.8;  // rib
    float n = 34.0, along = uv.x * n + s * 3.0;
    if (pixel * n > 0.9) return foliageDither() < 0.6 ? 1.0 : 0.0;
    float f = fract(along);
    float leaflet = 0.6 * (1.0 - 0.5 * s);  // leaflets narrow towards their tips
    return f < leaflet ? 0.8 + 0.4 * foliageRand(uint(floor(along)) + 7u, 5u) : 0.0;
}

// Spanish moss: grey strands hanging from the top edge (uv.y = 1) to random lengths.
float mossCard(uint seed, vec2 uv, float pixel) {
    const float n = 26.0;
    float col = floor(uv.x * n);
    uint h = foliageHash(seed + uint(col) * 977u);
    float len = 0.35 + 0.65 * foliageRand(h, 1u);
    float sway = 0.25 * sin(uv.y * 9.0 + foliageRand(h, 2u) * 6.0);
    float x = abs(fract(uv.x * n + sway) - 0.5);
    if (1.0 - uv.y > len) return 0.0;
    if (pixel * n > 0.7) return foliageDither() < 0.45 ? 1.0 : 0.0;
    return x < 0.22 ? 0.8 + 0.4 * foliageRand(h, 3u) : 0.0;
}

// Palmetto fan: stiff segments spreading from the middle of the bottom edge, split at the tips.
float fanCard(uint seed, vec2 uv, float pixel) {
    vec2 q = vec2(uv.x - 0.5, uv.y) * vec2(2.0, 1.0);
    float r = length(q), ang = atan(q.x, q.y);  // 0 = straight along the stalk
    if (r > 1.0 || r < 0.05 || abs(ang) > 1.25) return 0.0;
    const float n = 20.0;
    float s = (ang + 1.25) / 2.5 * n;
    if (pixel * n > 1.2) return foliageDither() < 0.55 ? 1.0 : 0.0;
    float f = fract(s), split = smoothstep(0.65, 1.0, r);
    float keep = 0.82 - 0.25 * split;
    if (f > keep || (split > 0.0 && abs(f - 0.5 * keep) < 0.08 * split)) return 0.0;
    return 0.8 + 0.35 * foliageRand(seed + uint(s), 6u);
}

float foliageLeaf(uint id, vec2 uv) {
    uint kind = id & 15u, seed = id >> 8;
    if (kind == 0u) return 1.0;
    float pixel = max(fwidth(uv.x), fwidth(uv.y));  // card widths per pixel
    if (kind == 1u) return leafCard(seed, uv, pixel, 7.0, 0.62, 0.26, 2u, 0.62);  // broadleaf
    if (kind == 2u) return frondCard(uv, pixel);
    if (kind == 3u) return leafCard(seed, uv, pixel, 8.0, 0.95, 0.07, 4u, 0.5);   // needles
    if (kind == 5u) return mossCard(seed, uv, pixel);
    if (kind == 6u) return leafCard(seed, uv, pixel, 10.0, 0.55, 0.24, 2u, 0.6);  // small leaves
    if (kind == 7u) return leafCard(seed, uv, pixel, 5.0, 0.4, 0.36, 2u, 0.5);    // blossoms
    if (kind == 8u) return fanCard(seed, uv, pixel);
    return 1.0;
}
