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

// Leaves scattered in a disc: `cells` x `cells` jittered cells, two pointed leaves in each.
float broadleafCard(uint seed, vec2 uv, float pixel) {
    const float cells = 7.0, len = 0.62, wide = 0.26;
    vec2 p = uv * 2.0 - 1.0;
    float disc = 1.0 - smoothstep(0.75, 1.0, length(p));
    float far = smoothstep(0.35, 0.7, pixel * cells);  // a leaf only a pixel or two long
    if (far >= 1.0) return foliageDither() < 0.62 * disc ? 1.0 : 0.0;
    vec2 q = uv * cells, base = floor(q);
    float shade = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
            for (uint k = 0u; k < 2u; ++k) {
                vec2 c = base + vec2(i, j);
                uint h = foliageHash(seed * 2u + k + foliageHash(uint(c.x + 64.0) * 131u + uint(c.y + 64.0)));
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
    if (far > 0.0 && foliageDither() < far) return foliageDither() < 0.62 * disc ? 1.0 : 0.0;
    return shade;
}

float foliageLeaf(uint id, vec2 uv) {
    uint kind = id & 15u, seed = id >> 8;
    if (kind == 0u) return 1.0;
    float pixel = max(fwidth(uv.x), fwidth(uv.y));  // card widths per pixel
    if (kind == 1u) return broadleafCard(seed, uv, pixel);
    return 1.0;
}
