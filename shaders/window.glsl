// Per-window glass look, included by pbr.frag. The windowId layout is in src/gen/windows.hpp:
// bit 31 = 0: real window, bits 28..29 = glass class, bit 30 = glass strip (uv.x counts panes),
// bits 0..27 = per-window seed. Glass is a smooth specular layer; behind it an interior-mapped
// room (lit or not) and maybe blinds or curtains. uv runs 0..1 over the opening (one pane).

const uint kGlassMaterial = 10u;  // Material::Glass in src/material_id.hpp
const uint kGlassHome = 0u, kGlassOffice = 1u, kGlassShop = 2u, kGlassCurtain = 3u;
const uint kWindowStrip = 0x40000000u;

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
const vec3 kRoomWalls[6] = vec3[](vec3(0.78, 0.74, 0.66), vec3(0.8, 0.8, 0.78),
                                  vec3(0.62, 0.7, 0.66), vec3(0.75, 0.62, 0.5),
                                  vec3(0.6, 0.66, 0.75), vec3(0.82, 0.72, 0.6));
const vec3 kFurniture[4] = vec3[](vec3(0.25, 0.16, 0.1), vec3(0.35, 0.36, 0.4),
                                  vec3(0.5, 0.2, 0.15), vec3(0.15, 0.2, 0.3));

// Room behind a window, in metres on the glass plane: x along uv.x, y up along uv.y, z into
// the building. lo/hi bound x and y (the floor is lo.y); glass outside them is spandrel.
struct Room {
    vec2 lo, hi;
    float depth;
};

// The room behind one opening `size` metres big, or behind a strip pane whose room spans
// `span` (x, metres) when span.x < span.y.
Room roomFor(uint cls, uint room, vec2 size, vec2 span) {
    Room r;
    float pad = max(0.6, 1.6 - 0.5 * size.x);
    r.lo = vec2(-pad, cls == kGlassShop ? -0.4 : -0.9);
    r.hi = vec2(size.x + pad, size.y + 0.35);
    if (span.x < span.y) {
        r.lo.x = span.x;
        r.hi.x = span.y;
    }
    if (cls == kGlassCurtain) {  // floor-to-floor glass: slab edge below, plenum above
        r.lo.y = 0.15;
        r.hi.y = size.y - 0.75;
    }
    float deep = cls == kGlassHome ? 3.5 : cls == kGlassShop ? 6.0 : 7.0;
    r.depth = deep * mix(0.8, 1.3, windowRand(room, 11u));
    return r;
}

// Interior mapping (van Dongen 2008): trace the view ray from the glass point p (z = 0) along
// dir (z > 0) to the wall, floor or ceiling it leaves the box through, plus one low furniture
// plane part-way in. Returns the radiance of what it hits: daylight fading with depth, and
// ceiling lights when the room is lit.
vec3 interior(uint cls, uint room, Room r, vec3 p, vec3 dir, float lit, vec3 lamp) {
    if (p.y < r.lo.y || p.y > r.hi.y)  // back-painted spandrel glass in front of slab / plenum
        return vec3(0.004);
    dir = vec3(sign(dir.xy) * max(abs(dir.xy), vec2(1e-4)), max(dir.z, 1e-3));
    vec3 far = vec3(dir.x > 0.0 ? r.hi.x : r.lo.x, dir.y > 0.0 ? r.hi.y : r.lo.y, r.depth);
    vec3 ts = (far - p) / dir;
    float t = min(min(ts.x, ts.y), ts.z);
    vec3 h = p + dir * t;
    vec3 wall = kRoomWalls[int(windowRand(room, 12u) * 5.99)];
    if (cls != kGlassHome) wall = mix(wall, vec3(0.6), 0.5);
    vec3 albedo;
    float edge;  // distance to the face's nearest edge, for corner darkening
    bool ceiling = false;
    if (t == ts.z) {
        albedo = wall;
        edge = min(min(h.x - r.lo.x, r.hi.x - h.x), min(h.y - r.lo.y, r.hi.y - h.y));
    } else if (t == ts.x) {
        albedo = wall * 0.85;
        edge = min(min(h.y - r.lo.y, r.hi.y - h.y), r.depth - h.z);
    } else {
        edge = min(min(h.x - r.lo.x, r.hi.x - h.x), r.depth - h.z);
        ceiling = dir.y > 0.0;
        if (ceiling) albedo = vec3(0.85);
        else if (cls == kGlassHome)  // wooden boards
            albedo = vec3(0.34, 0.21, 0.11) * mix(0.8, 1.15, windowRand(uint(h.x * 6.0 + 1024.0), room));
        else if (cls == kGlassShop) albedo = vec3(0.6, 0.58, 0.55);
        else albedo = vec3(0.16, 0.17, 0.2);  // carpet
    }
    // Furniture: a sofa, desk row or shelf at fz, across part of the room, up to fh.
    float fz = r.depth * mix(0.3, 0.65, windowRand(room, 13u));
    float fh = cls == kGlassShop ? 1.6 : mix(0.7, 1.0, windowRand(room, 14u));
    float w = r.hi.x - r.lo.x;
    float fx0 = r.lo.x + w * mix(0.0, 0.4, windowRand(room, 15u));
    float fx1 = fx0 + w * mix(0.35, 0.6, windowRand(room, 16u));
    float tf = (fz - p.z) / dir.z;
    vec3 hf = p + dir * tf;
    if (tf < t && hf.y < r.lo.y + fh && hf.x > fx0 && hf.x < fx1) {
        t = tf;
        h = hf;
        ceiling = false;
        albedo = kFurniture[int(windowRand(room, 17u) * 3.99)];
        if (cls == kGlassShop)  // shelves of goods
            albedo = kRoomWalls[int(windowRand(uint(h.y * 3.0) + uint(h.x * 2.0 + 1024.0) * 7u, room) * 5.99)] *
                     (0.5 + 0.5 * step(0.15, fract((h.y - r.lo.y) * 2.5)));
        edge = min(min(hf.x - fx0, fx1 - hf.x), r.lo.y + fh - hf.y);
    }
    float ao = mix(0.55, 1.0, smoothstep(0.0, 0.5, edge));
    float day = 0.1 * mix(1.0, 0.35, h.z / r.depth) * (ceiling ? 0.6 : 1.0);
    vec3 light = vec3(day);
    if (lit > 0.0) {
        float lamps;
        if (cls == kGlassHome) {  // one lamp in the middle of the ceiling
            vec3 l = vec3(0.5 * (r.lo.x + r.hi.x), r.hi.y - 0.2, 0.5 * r.depth) - h;
            lamps = 1.6 / (1.0 + dot(l, l) * 0.5);
        } else {
            lamps = cls == kGlassShop ? 0.25 : 0.4;
        }
        light += lit * lamp * lamps;
        if (ceiling && cls != kGlassHome) {  // ceiling light panels on a 2.4 m grid
            vec2 g = fract(vec2(h.x, h.z) / vec2(2.4, 2.4));
            float panel = step(0.25, g.x) * step(g.x, 0.75) * step(0.4, g.y) * step(g.y, 0.6);
            return lamp * panel * lit * 1.5 + albedo * light * ao;
        }
    }
    return albedo * light * ao;
}

// Rewrites the glass's base (diffuse: blinds), roughness and f0; returns the radiance coming
// through it from the room. `id` dresses the pane (blinds, coating), `room` the room behind;
// uv runs 0..1 over the pane, `size` is the pane in metres, `dir` the view ray in room space
// and `span` the room's x extent for strips (see roomFor).
vec3 windowLook(uint id, uint room, vec2 uv, vec2 size, vec3 dir, vec2 span, vec3 tint, float pixelSpan,
                inout vec3 base, inout float roughness, inout vec3 f0) {
    uint cls = (id >> 28) & 3u;
    // Offices are let floor by floor: lights and blinds follow the tenant (id bits 20..27,
    // shared by the panes of a glass strip) with a little variation per room.
    bool commercial = cls == kGlassOffice || cls == kGlassCurtain;
    uint tenant = (id >> 20) & 0xFFu;
    float lit = cls == kGlassShop ? 1.0
              : commercial ? step(windowRand(tenant, 1u), 0.3) * step(windowRand(room, 1u), 0.85)
                           : step(windowRand(room, 1u), 0.15);
    vec3 lamp = cls == kGlassHome ? vec3(1.0, 0.78, 0.5) : vec3(0.92, 0.96, 1.0);

    // Average unresolved panes to retain the faÃ§ade's reflected light and the
    // expected room illumination through the transition to painted windows.
    float resolved = 1.0 - smoothstep(0.15, 0.8, pixelSpan);
    float litMean = cls == kGlassShop ? 1.0 : commercial ? 0.255 : 0.15;
    vec3 transmit = cls == kGlassCurtain ? tint * 0.55 : mix(vec3(1.0), tint, 0.5);
    vec3 mean = transmit * (vec3(0.035) + litMean * lamp * (commercial ? 0.34 : 0.19));
    vec3 meanF0 = cls == kGlassCurtain ? tint * 0.185 : vec3(cls == kGlassOffice ? 0.07 : 0.045);
    if (resolved <= 0.0) {
        base = vec3(commercial ? 0.07 : 0.09);
        roughness = 0.09;
        f0 = meanF0;
        return mean;
    }

    Room r = roomFor(cls, room, size, span);
    vec3 inside = interior(cls, room, r, vec3(uv * size, 0.0), dir, lit, lamp);
    base = vec3(0.0);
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
            // Slats 12 per metre; faded to their mean (0.91) once one is under ~2 pixels.
            float k = uv.y * size.y * 12.0;
            float slat = mix(0.7 + 0.3 * step(0.3, fract(k)), 0.91,
                             smoothstep(0.25, 0.6, fwidth(k)));
            float drop = mix(0.15, 0.9, windowRand(tenant, 7u)) + 0.2 * (windowRand(id, 7u) - 0.5);
            cover = step(1.0 - drop, uv.y) * slat;
        }
    }
    base = mix(vec3(commercial ? 0.07 : 0.09), blind * cover * 0.6, resolved);
    roughness = mix(0.09, roughness, resolved);
    f0 = mix(meanF0, f0, resolved);
    return mix(mean, transmit * (inside * (1.0 - cover) + cover * lit * lamp * 0.12), resolved);
}

// LOD2 painted facade (windowId bit 31; layout in src/gen/facade.cpp paintedFacadeId): uv
// repeats a module of the given size with one window in it. Returns the window's coverage of
// this pixel, box-filtered and fading to the mean when modules shrink below a few pixels (no
// shimmer on the far skyline), along with the pane ID and how well it is resolved.
float paintedWindow(uint id, vec2 uv, out uint winId, out float resolved) {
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
    resolved = 1.0 - far;
    return mix(c.x * c.y, mean, far);
}

// Painted room lights are a procedural texture in facade UV space. Keep the
// floor and pane decisions separate so a lit floor can be full or scattered.
vec3 paintedRoomLight(uint id, float resolved) {
    uint tenant = (id >> 20) & 255u;
    float floorUse = windowRand(tenant, 31u);
    float lit = floorUse < 0.05 ? 1.0
              : floorUse < 0.35 ? step(windowRand(id, 32u), 0.22) : 0.0;
    float coverage = mix(0.05 + 0.30 * 0.22, lit, resolved);
    return vec3(1.0, 0.76, 0.41) * (0.28 * coverage);
}
