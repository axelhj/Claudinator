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
    // Offices are let floor by floor: lights and blinds follow the tenant (id bits 20..27,
    // shared by the panes of a glass strip) with a little variation per pane.
    bool commercial = cls == kGlassOffice || cls == kGlassCurtain;
    uint tenant = (id >> 20) & 0xFFFu;
    float lit = cls == kGlassShop ? 1.0
              : commercial ? step(windowRand(tenant, 1u), 0.3) * step(windowRand(id, 1u), 0.85)
                           : step(windowRand(id, 1u), 0.15);
    vec3 lamp = cls == kGlassHome ? vec3(1.0, 0.78, 0.5) : vec3(0.92, 0.96, 1.0);
    float room = mix(0.5, 1.0, uv.y);  // ceiling lights: brighter toward the top
    vec3 emissive = lit * lamp * (cls == kGlassShop ? 0.3 : 0.45) * room;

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
    } else if (commercial) {
        blind = vec3(0.6, 0.6, 0.58);
        if (windowRand(tenant, 6u) < 0.4 && windowRand(id, 6u) < 0.75) {  // venetian blinds
            float slat = 0.7 + 0.3 * step(0.3, fract(uv.y * 36.0));
            float drop = mix(0.15, 0.9, windowRand(tenant, 7u)) + 0.2 * (windowRand(id, 7u) - 0.5);
            cover = step(1.0 - drop, uv.y) * slat;
        }
    }
    base = mix(base, blind, cover);
    return emissive * (1.0 - 0.7 * cover);
}

// LOD2 painted facade (windowId bit 31; layout in src/gen/facade.cpp paintedFacadeId): uv
// repeats a module of the given size with one window in it. Returns the window's coverage of
// this pixel, box-filtered and fading to the mean when modules shrink below a few pixels (no
// shimmer on the far skyline), and the window's own id and uv for windowLook().
float paintedWindow(uint id, vec2 uv, out uint winId, out vec2 winUv) {
    vec2 module = vec2(float((id >> 22) & 127u), float((id >> 16) & 63u)) * 0.1;
    vec2 size = vec2(float((id >> 11) & 31u), float((id >> 6) & 31u)) / 31.0 * module;
    float sill = float((id >> 2) & 15u) / 15.0 * module.y;
    vec2 cell = floor(uv / module);
    vec2 local = uv - cell * module;
    vec2 lo = vec2(0.5 * (module.x - size.x), sill), hi = lo + size;

    vec2 fw = max(fwidth(uv), vec2(1e-4));
    vec2 c = clamp((min(local + 0.5 * fw, hi) - max(local - 0.5 * fw, lo)) / fw, 0.0, 1.0);
    float mean = size.x * size.y / (module.x * module.y);
    float far = smoothstep(0.25, 0.8, max(fw.x / module.x, fw.y / module.y));
    uint cls = (id >> 29) & 3u;
    uint seed = windowHash(uint(int(cell.x) + 4096) * 73856093u ^ uint(int(cell.y) + 4096) * 19349663u
                           ^ (id & 3u) * 83492791u);
    uint tenant = windowHash(uint(int(cell.y) + 4096) ^ (id & 3u) * 83492791u) & 0xFFu;  // per floor
    winId = (seed & 0x000FFFFFu) | 1u | (tenant << 20) | (cls << 28);
    winUv = clamp((local - lo) / max(size, vec2(1e-3)), 0.0, 1.0);
    return mix(c.x * c.y, mean, far);
}
