// Per-window glass look, included by pbr.frag. The windowId layout is in src/gen/windows.hpp:
// bit 31 = 0: real window, bits 28..30 = glass class, bits 0..27 = per-window seed.
// Glass is one smooth specular layer over a diffuse "inside" (dim room, blinds or curtains),
// plus emission when the room's lights are on. uv runs 0..1 over the opening.

const uint kGlassMaterial = 10u;  // Material::Glass in src/material_id.hpp
const uint kGlassHome = 0u, kGlassOffice = 1u, kGlassShop = 2u, kGlassCurtain = 3u;

uint windowHash(uint x) {  // lowbias32
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
float windowRand(uint id, uint salt) {
    return float(windowHash(id ^ (salt * 0x9E3779B9u)) >> 8) * (1.0 / 16777216.0);
}

const vec3 kBlindColors[5] = vec3[](vec3(0.85, 0.82, 0.74), vec3(0.9, 0.9, 0.88),
                                    vec3(0.7, 0.62, 0.5), vec3(0.45, 0.55, 0.65),
                                    vec3(0.6, 0.25, 0.2));

// Rewrites the glass's base (diffuse inside), roughness and f0; returns emitted radiance.
vec3 windowLook(uint id, vec2 uv, vec3 tint, inout vec3 base, inout float roughness,
                inout vec3 f0) {
    uint cls = (id >> 28) & 7u;
    float lightChance = cls == kGlassShop ? 1.0 : (cls == kGlassHome ? 0.15 : 0.3);
    float lit = step(windowRand(id, 1u), lightChance);
    vec3 lamp = cls == kGlassHome ? vec3(1.0, 0.78, 0.5) : vec3(0.92, 0.96, 1.0);
    float room = mix(0.5, 1.0, uv.y);  // ceiling lights: brighter toward the top
    vec3 emissive = lit * lamp * (cls == kGlassShop ? 0.3 : 0.45) * room;
    if (cls == kGlassShop)  // shelves and displays: darker blocks inside
        emissive *= 0.6 + 0.4 * step(0.5, fract(uv.x * 3.0 + windowRand(id, 10u))) * step(0.35, uv.y);

    base = tint * vec3(0.035, 0.033, 0.03) * mix(0.6, 1.5, windowRand(id, 2u)) * room;
    roughness = mix(0.02, 0.08, windowRand(id, 3u));
    f0 = cls == kGlassCurtain ? tint * mix(0.12, 0.25, windowRand(id, 4u))
                              : vec3(cls == kGlassOffice ? 0.07 : 0.045);

    float cover = 0.0;
    vec3 blind = kBlindColors[int(windowRand(id, 5u) * 4.99)];
    if (cls == kGlassHome) {
        if (windowRand(id, 6u) < 0.55)  // roller blind down from the top
            cover = step(1.0 - mix(0.1, 0.7, windowRand(id, 7u)), uv.y);
        if (windowRand(id, 8u) < 0.3) {  // curtains drawn in from both sides
            float side = mix(0.12, 0.3, windowRand(id, 9u));
            cover = max(cover, step(uv.x, side) + step(1.0 - side, uv.x));
        }
    } else if (cls == kGlassOffice || cls == kGlassCurtain) {
        blind = vec3(0.8, 0.8, 0.78);
        if (windowRand(id, 6u) < 0.5) {  // venetian blinds: slats with dark gaps
            float slat = 0.7 + 0.3 * step(0.3, fract(uv.y * 36.0));
            cover = step(1.0 - mix(0.15, 1.0, windowRand(id, 7u)), uv.y) * slat;
        }
    }
    base = mix(base, blind, cover);
    return emissive * (1.0 - 0.7 * cover);
}
