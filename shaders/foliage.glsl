// Cut-out foliage cards (src/gen/plant_parts.hpp): Material::Leaves faces whose windowId
// carries the pattern (bits 0..3, plant::Pattern) and a per-card seed (bits 8..27); uv runs
// 0..1 across the card. The leafy patterns are baked once (bake_leaves.frag, uLeaves); drawing
// reads them: a card picks one of kLeafVariants by its seed, mirrored by two more bits. foliageLeaf returns 0 where the card is empty, else a brightness for
// the leaf there. Where leaves get smaller than a pixel or two the pattern turns into a dither
// of its coverage, so distant crowns neither shimmer nor thin out.

const uint kLeavesMaterial = 16u;  // Material::Leaves in src/material_id.hpp
const int kLeafVariants = 4;       // = Materials::kLeafVariants
const float kShellTile = 8.0;      // leaf cells across a baked shell tile
layout(binding = 9) uniform sampler2DArray uLeaves;  // src/materials.hpp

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
    // Leaf centres lie within 0.88 of the middle, so nothing reaches past 0.88 + len cells.
    if (length(p) > 0.88 + 2.0 * len / cells) return 0.0;
    vec2 q = uv * cells, base = floor(q), f = q - base;
    float shade = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            // Skip a neighbour cell whose nearest point is further than a leaf's length.
            vec2 gap = vec2(i == 0 ? 0.0 : (i > 0 ? 1.0 - f.x : f.x), j == 0 ? 0.0 : (j > 0 ? 1.0 - f.y : f.y));
            if (dot(gap, gap) > len * len) continue;
            vec2 c = base + vec2(i, j);
            uint ch = foliageHash(uint(c.x + 64.0) * 131u + uint(c.y + 64.0));
            for (uint k = 0u; k < per; ++k) {
                uint h = foliageHash(seed * 4u + k + ch);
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
        }
    if (far > 0.0 && foliageDither() < far) return foliageDither() < cover * disc ? 1.0 : 0.0;
    return shade;
}

// Leaves tiled without end over a crown's shell: q in leaf cells (src/gen plant::shell),
// `pixel` cells per pixel. Cover is a little over half: the gaps show what lies inside.
float leafShell(uint seed, vec2 q, float pixel, float len, float wide, uint per, float cover, float wrap) {
    float far = smoothstep(0.35, 0.7, pixel / len * 0.62);
    if (far >= 1.0) return foliageDither() < cover ? 1.0 : 0.0;
    vec2 base = floor(q), f = q - base;
    float shade = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            vec2 gap = vec2(i == 0 ? 0.0 : (i > 0 ? 1.0 - f.x : f.x), j == 0 ? 0.0 : (j > 0 ? 1.0 - f.y : f.y));
            if (dot(gap, gap) > len * len) continue;
            vec2 c = base + vec2(i, j), cw = mod(c, wrap);  // the same leaves every `wrap` cells
            uint ch = foliageHash(uint(int(cw.x) + 8192) * 131u + uint(int(cw.y) + 8192));
            for (uint k = 0u; k < per; ++k) {
                uint h = foliageHash(seed * 4u + k + ch);
                vec2 centre = c + vec2(foliageRand(h, 1u), foliageRand(h, 2u));
                float a = foliageRand(h, 3u) * 6.2831853;
                vec2 d = mat2(cos(a), -sin(a), sin(a), cos(a)) * (q - centre);
                float x = d.x / len;
                if (abs(x) < 1.0 && abs(d.y) < wide * (1.0 - x * x)) {
                    float rib = smoothstep(0.0, 0.04, abs(d.y));
                    shade = max(shade, (0.7 + 0.55 * foliageRand(h, 4u)) * (0.85 + 0.15 * rib));
                }
            }
        }
    if (far > 0.0 && foliageDither() < far) return foliageDither() < cover ? 1.0 : 0.0;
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

// Grass blades rising from the bottom edge (uv.y = 0), leaning and tapering, shorter towards
// the card's sides so a tuft reads as a dome; darker at the roots.
float bladesCard(uint seed, vec2 uv, float pixel) {
    const float n = 24.0;
    float edge = abs(uv.x * 2.0 - 1.0);
    float dome = 1.0 - 0.6 * edge * edge;
    if (pixel * n > 1.5) return foliageDither() < 0.4 * (1.0 - uv.y / dome) ? 0.8 : 0.0;
    float col = floor(uv.x * n), best = 0.0;
    for (int k = -1; k <= 1; ++k) {
        float c = col + float(k);
        uint h = foliageHash(seed * 31u + uint(c + 32.0));
        float height = (0.45 + 0.55 * foliageRand(h, 1u)) * dome;
        float y = uv.y / height;
        if (y > 1.0) continue;
        float lean = (foliageRand(h, 2u) - 0.5) * 2.0;  // columns at the tip
        float x = uv.x * n - (c + 0.5 + (foliageRand(h, 3u) - 0.5) * 0.6) - lean * y * y;
        if (abs(x) < 0.42 * (1.0 - y)) best = max(best, (0.75 + 0.4 * foliageRand(h, 4u)) * (0.55 + 0.45 * y));
    }
    return best;
}

// A baked pattern at `t` in `layer`: where leaves get smaller than a pixel or two (`far`, as in
// leafCard) a dither of its coverage `cover` (inside the card's disc: `disc`).
float bakedLeaf(int layer, vec2 t, float far, float cover, float disc) {
    if (far >= 1.0) return foliageDither() < cover * disc ? 1.0 : 0.0;
    vec2 s = texture(uLeaves, vec3(t, float(layer))).rg;
    if (far > 0.0 && foliageDither() < far) return foliageDither() < cover * disc ? 1.0 : 0.0;
    return s.g > 0.5 ? 1.5 * s.r / s.g : 0.0;
}

// A card of a baked kind (0 broadleaf, 1 needles, 2 small leaves, 3 blossoms).
float bakedCard(int kind, uint seed, vec2 uv, float pixel, float cells, float len, float cover) {
    if ((seed & 4u) != 0u) uv.x = 1.0 - uv.x;
    if ((seed & 8u) != 0u) uv.y = 1.0 - uv.y;
    float far = smoothstep(0.35, 0.7, pixel * cells / len * 0.62);
    float disc = 1.0 - smoothstep(0.75, 1.0, length(uv * 2.0 - 1.0));
    return bakedLeaf(2 + kind * kLeafVariants + int(seed & 3u), uv, far, cover, disc);
}

// A shell (uv in leaf cells): the tile, shifted by the seed.
float bakedShell(int layer, uint seed, vec2 uv, float pixel, float len, float cover) {
    vec2 shift = vec2(foliageRand(seed, 7u), foliageRand(seed, 8u)) * kShellTile;
    float far = smoothstep(0.35, 0.7, pixel / len * 0.62);
    return bakedLeaf(layer, (uv + shift) / kShellTile, far, cover, 1.0);
}

float foliageLeaf(uint id, vec2 uv) {
    uint kind = id & 15u, seed = id >> 8;
    if (kind == 0u) return 1.0;
    float pixel = max(fwidth(uv.x), fwidth(uv.y));  // card widths (shells: leaf cells) per pixel
    if (kind == 1u) return bakedCard(0, seed, uv, pixel, 7.0, 0.62, 0.62);  // broadleaf
    if (kind == 2u) return frondCard(uv, pixel);
    if (kind == 3u) return bakedCard(1, seed, uv, pixel, 8.0, 0.95, 0.5);   // needles
    if (kind == 4u) return bladesCard(seed, uv, pixel);
    if (kind == 5u) return mossCard(seed, uv, pixel);
    if (kind == 6u) return bakedCard(2, seed, uv, pixel, 10.0, 0.55, 0.6);  // small leaves
    if (kind == 7u) return bakedCard(3, seed, uv, pixel, 5.0, 0.4, 0.5);    // blossoms
    if (kind == 8u) return fanCard(seed, uv, pixel);
    if (kind == 9u) return bakedShell(0, seed, uv, pixel, 0.62, 0.45);      // leaf shell
    if (kind == 10u) return bakedShell(1, seed, uv, pixel, 0.95, 0.55);     // needle shell
    return 1.0;
}

// The shadow pass's cut-out: the same outline, but leafy cards (broadleaf, needles, small
// leaves, blossoms) as one round blob per cell, so sunlight still breaks through in specks.
// (The full pattern in the shadow maps cost ~25 ms a frame among the plaza trees.)
bool foliageShadowKeep(uint id, vec2 uv) {
    uint kind = id & 15u, seed = id >> 8;
    if (kind == 9u || kind == 10u) {  // shells: a blob per cell, no outline
        vec2 c = floor(uv);
        uint h = foliageHash(seed * 4u + foliageHash(uint(int(c.x) + 8192) * 131u + uint(int(c.y) + 8192)));
        vec2 centre = c + 0.25 + 0.5 * vec2(foliageRand(h, 1u), foliageRand(h, 2u));
        return length(uv - centre) < 0.4 + 0.15 * foliageRand(h, 3u);
    }
    if (kind != 1u && kind != 3u && kind != 6u && kind != 7u) return foliageLeaf(id, uv) > 0.0;
    vec2 p = uv * 2.0 - 1.0;
    if (dot(p, p) > 0.9) return false;
    float cells = kind == 6u ? 7.0 : 5.0;
    vec2 q = uv * cells, c = floor(q);
    uint h = foliageHash(seed * 4u + foliageHash(uint(c.x + 64.0) * 131u + uint(c.y + 64.0)));
    vec2 centre = c + 0.25 + 0.5 * vec2(foliageRand(h, 1u), foliageRand(h, 2u));
    return length(q - centre) < 0.42 + 0.2 * foliageRand(h, 3u);
}
