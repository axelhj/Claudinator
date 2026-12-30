                                                                                              
                                                                                                
                                                                                               
                                                                                            

const uint kGlassMaterial = 10u;                                           
const uint kGlassHome = 0u, kGlassOffice = 1u, kGlassShop = 2u, kGlassCurtain = 3u;
const uint kWindowStrip = 0x40000000u;

uint windowHash(uint x) {              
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

                                                                                            
                                                                                         
struct Room {
    vec2 lo, hi;
    float depth;
};

                                                                                         
                                           
Room roomFor(uint cls, uint room, vec2 size, vec2 span) {
    Room r;
    float pad = max(0.6, 1.6 - 0.5 * size.x);
    r.lo = vec2(-pad, cls == kGlassShop ? -0.4 : -0.9);
    r.hi = vec2(size.x + pad, size.y + 0.35);
    if (span.x < span.y) {
        r.lo.x = span.x;
        r.hi.x = span.y;
    }
    if (cls == kGlassCurtain) {                                                        
        r.lo.y = 0.15;
        r.hi.y = size.y - 0.75;
    }
    float deep = cls == kGlassHome ? 3.5 : cls == kGlassShop ? 6.0 : 7.0;
    r.depth = deep * mix(0.8, 1.3, windowRand(room, 11u));
    return r;
}

                                                                                              
                                                                                              
                                                                                           
                                       
#include "window_display.glsl"

vec3 interior(uint cls, uint room, Room r, vec3 p, vec3 dir, float lit, vec3 lamp, float pixel) {
    if (p.y < r.lo.y || p.y > r.hi.y)                                                          
        return vec3(0.004);
    // A view perpendicular to the window has zero lateral components.
    // sign(0) would select the near wall and divide by zero.
    vec2 side = mix(vec2(-1.), vec2(1.), greaterThanEqual(dir.xy, vec2(0)));
    dir = vec3(side * max(abs(dir.xy), vec2(1e-4)), max(dir.z, 1e-3));
    vec3 far = vec3(dir.x > 0.0 ? r.hi.x : r.lo.x, dir.y > 0.0 ? r.hi.y : r.lo.y, r.depth);
    vec3 ts = (far - p) / dir;
    float t = min(min(ts.x, ts.y), ts.z);
    vec3 h = p + dir * t;
    vec3 wall = kRoomWalls[int(windowRand(room, 12u) * 5.99)];
    if (cls != kGlassHome) wall = mix(wall, vec3(0.6), 0.5);
    vec3 albedo;
    float edge;                                                              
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
        else if (cls == kGlassHome)                  
            albedo = vec3(0.34, 0.21, 0.11) * mix(0.8, 1.15, windowRand(uint(h.x * 6.0 + 1024.0), room));
        else if (cls == kGlassShop) {
            vec2 tile = vec2(h.x-r.lo.x,h.z) / .62;
            float grout = min(abs(fract(tile.x)-.5),abs(fract(tile.y)-.5))*.62;
            float aa = max(.003,pixel*(1.+.15*t));
            albedo = mix(vec3(.51,.429,.31),vec3(.72,.67,.53),.5+.5*cos(3.141593*tile.x)*cos(3.141593*tile.y));
            albedo *= 1.-.52*displayEdge(grout-.008,aa)*(1.-smoothstep(.045,.15,aa));
        }
        else albedo = vec3(0.16, 0.17, 0.2);           
    }
                                                                                     
    uint style = cls == kGlassShop ? shopStyle(room) : kDesk;
    float fz = r.depth * mix(0.3, 0.65, windowRand(room, 13u));
    float fh = cls == kGlassShop ? (style == kShelf ? 1.32 : 1.14) : mix(0.7, 1.0, windowRand(room, 14u));
    float w = r.hi.x - r.lo.x;
    float fx0 = r.lo.x + w * mix(0.0, 0.4, windowRand(room, 15u));
    float fx1 = fx0 + w * mix(0.35, 0.6, windowRand(room, 16u));
    float tf = (fz - p.z) / dir.z;
    vec3 hf = p + dir * tf;
    bool furniture = tf < t && hf.y < r.lo.y + fh && hf.x > fx0 && hf.x < fx1;
    if (furniture) {
        t = tf;
        h = hf;
        ceiling = false;
        albedo = kFurniture[int(windowRand(room, 17u) * 3.99)];
        edge = min(min(hf.x - fx0, fx1 - hf.x), r.lo.y + fh - hf.y);
    }
    if ((cls == kGlassShop || cls == kGlassHome) && (furniture || t != ts.y)) {
        float aa = max(.003, pixel * (1. + .15*t));
        vec2 face = vec2(furniture ? h.x - fx0 : t == ts.z ? h.x - r.lo.x : h.z, h.y - r.lo.y);
        float extent = furniture ? fx1 - fx0 : t == ts.z ? w : r.depth;
        albedo = roomFinish(cls, room, style, face, extent, aa, furniture, t == ts.z, fh, albedo);
    }
    float ao = mix(0.55, 1.0, smoothstep(0.0, 0.5, edge));
    float day = 0.1 * mix(1.0, 0.35, h.z / r.depth) * (ceiling ? 0.6 : 1.0);
    vec3 light = vec3(day);
    if (lit > 0.0) {
        float lamps;
        if (cls == kGlassHome) {                                          
            vec3 l = vec3(0.5 * (r.lo.x + r.hi.x), r.hi.y - 0.2, 0.5 * r.depth) - h;
            lamps = 1.6 / (1.0 + dot(l, l) * 0.5);
        } else {
            lamps = .4;
            if (cls == kGlassShop) {
                bool cool = ((room >> 1u) & 15u) == 4u;
                lamp = mix(lamp, cool ? vec3(.86,1.,.98) : vec3(1.,.73,.46),.68);
                vec2 spotUv = fract(vec2(h.x-r.lo.x,h.z)/2.4)-.5;
                float pools = 1. / (1. + 6.*dot(spotUv,spotUv));
                lamps = .31 + pools * (.25 + .48*smoothstep(.7,2.9,h.y-r.lo.y));
            }
        }
        light += lit * lamp * lamps;
        if (ceiling && cls != kGlassHome) {                                         
            vec2 g = abs(fract(vec2(h.x-r.lo.x, h.z) / 2.4) - .5) - vec2(.25,.10);
            float aa = max(.002, pixel * (1. + .15*t) / 2.4);
            float panel = 1. - smoothstep(-aa, aa, max(g.x,g.y));
            panel = mix(panel, .10, smoothstep(.06,.20,aa));
            return lamp * panel * lit * 1.5 + albedo * light * ao;
        }
    }
    return albedo * light * ao;
}

                                                                                             
                                                                                             
                                                                                             
                                                           


float floorLight(uint cls, uint tenant) {
    if (cls == kGlassShop) return 1.0;
    return step(windowRand(tenant, 1u), cls == kGlassHome ? .19 : .30);
}


float bayTransmission(uint tenant, float bay, float width) {
    float dim = windowRand(tenant ^ uint(max(floor(bay * .5), 0.)) * 0x9E3779B9u, 24u);
    return mix(.52 + .48 * dim, .76, smoothstep(.5, 1.6, width));
}

vec3 lampTint(uint cls, uint tenant) {
    if (cls == kGlassHome) return vec3(1., .78, .50);
    return mix(vec3(1., .79, .58), vec3(.87, .94, 1.), windowRand(tenant, 27u));
}

// Vertical sun-facing panes reflect more of the bright sky. Preserve the
// lights behind the glazing as the street darkens.
float officeVisibility(vec3 normal) {
    float sun = smoothstep(0., .30, dot(normal, kSunDir) + .08 * uDaylight.w);
    return mix(mix(.68, .50, sun), .94, uDaylight.y);
}

vec3 glassReflectance(uint cls, vec3 tint) {
    float daylight = 1. - uDaylight.y;
    if (cls == kGlassCurtain) return tint * (.185 + .055 * daylight);
    return vec3(cls == kGlassOffice ? .07 + .05 * daylight : .045);
}

vec3 glassMean(uint cls, uint tenant, vec3 tint, float lit) {
    vec3 transmit = cls == kGlassCurtain ? tint * .55 : mix(vec3(1.), tint, .5);
    float day = mix(.027, .004, uDaylight.z);
    return transmit * (day + lampTint(cls,tenant) * lit * (cls == kGlassHome ? .16 : .23));
}

vec3 windowLook(uint id, uint room, vec2 uv, vec2 size, vec3 dir, vec2 span, vec3 tint, float pixelSpan, vec3 normal,
                inout vec3 base, inout float roughness, inout vec3 f0) {
    uint cls = (id >> 28) & 3u;
                                                                                           
                                                                              
    bool commercial = cls == kGlassOffice || cls == kGlassCurtain;
    uint tenant = (id >> 20) & 0xFFu;
    float lit = floorLight(cls, tenant);
    vec3 lamp = lampTint(cls, tenant);
    float resolved = 1.0 - smoothstep(.08, .42, pixelSpan);
    // Reduce contrast against the same distant average used by painted windows.
    if (commercial) resolved *= officeVisibility(normal);
    vec3 transmit = cls == kGlassCurtain ? tint * .55 : mix(vec3(1.), tint, .5);
    vec3 mean = glassMean(cls, tenant, tint, lit);
    vec3 meanF0 = glassReflectance(cls, tint);
    if (resolved <= 0.0) {
        base = vec3(commercial ? 0.07 : 0.09);
        roughness = 0.09;
        f0 = meanF0;
        return mean;
    }

    Room r = roomFor(cls, room, size, span);
    float pixel = pixelSpan * max(size.x,size.y);
    vec3 inside = interior(cls, room, r, vec3(uv * size, 0.0), dir, lit, lamp, pixel);
    base = vec3(0.0);
    roughness = mix(0.02, 0.08, windowRand(id, 3u));
    f0 = cls == kGlassCurtain ? tint * mix(0.12, 0.25, windowRand(id, 4u))
                              : vec3(cls == kGlassOffice ? 0.07 : 0.045);
    float cover = 0.0;
    vec3 blind = kBlindColors[int(windowRand(id, 5u) * 4.99)];
    if (cls == kGlassHome) {
        if (windowRand(id, 6u) < 0.55)                                   
            cover = step(1.0 - mix(0.1, 0.7, windowRand(id, 7u)), uv.y);
        if (windowRand(id, 8u) < 0.3) {                                      
            float side = mix(0.12, 0.3, windowRand(id, 9u));
            cover = max(cover, step(uv.x, side) + step(1.0 - side, uv.x));
        }
    } else if (commercial) {
        blind = vec3(0.6, 0.6, 0.58);
        if (windowRand(tenant, 6u) < 0.4 && windowRand(id, 6u) < 0.75) {                    
                                                                                          
            float k = uv.y * size.y * 12.0;
            float slat = mix(0.7 + 0.3 * step(0.3, fract(k)), 0.91,
                             smoothstep(0.25, 0.6, fwidth(k)));
            float drop = mix(0.15, 0.9, windowRand(tenant, 7u)) + 0.2 * (windowRand(id, 7u) - 0.5);
            cover = step(1.0 - drop, uv.y) * slat;
        }
    }
    // Give clear panes a cool diffuse floor, fading to the same distant
    // average. Gentle pleats break up side curtains in close street views.
    if (cls == kGlassHome && cover>0. && pixelSpan<.06) {
        float folds = sin(uv.x*size.x*48.+windowRand(id,9u)*6.);
        blind *= 1.+.16*folds*(1.-smoothstep(.012,.06,pixelSpan));
    }
    vec3 pane = vec3(.043,.061,.079) * mix(.82,1.14,windowRand(id,3u));
    vec3 visible = mix(pane,blind*.54,cover);
    base = mix(vec3(commercial ? 0.07 : 0.09), visible, resolved);
    roughness = mix(0.09, roughness, resolved);
    f0 = mix(meanF0, f0, resolved);
    return mix(mean, transmit * (inside * (1.0 - cover) + cover * lit * lamp * 0.12), resolved);
}

                                                                                          
                                                                                             
                                                                                             
                                                                                   


float paintedWindow(uint id, vec2 uv, out uint tenant, out vec3 tint, out float lit) {
    vec2 size = vec2(float((id >> 17) & 31u), float((id >> 12) & 31u)) / 31.;
    vec2 lo = vec2(.5 * (1. - size.x), float((id >> 8) & 15u) / 15.);
    vec2 local = fract(uv);
    vec2 fw = max(fwidth(uv), vec2(1e-4));
    vec2 c = clamp((min(local + .5 * fw, lo + size) - max(local - .5 * fw, lo)) / fw, 0., 1.);
    c = mix(c, size, smoothstep(vec2(.20), vec2(.85), fw));
    uint cls = (id >> 29) & 3u;
    tint = .5 + vec3(uvec3(id >> 22, id >> 24, id >> 26) & 3u) / 6.;
    tenant = (id + 73u * uint(max(floor(uv.y), 0.))) & 255u;
    lit = floorLight(cls, tenant);
    if (size.x > .97) {
        lit *= bayTransmission(tenant, uv.x, fw.x);
        vec2 edge = min(local, 1. - local);
        vec2 bars = clamp((vec2(.024, .012) + .5*fw - edge) / fw, 0., 1.);
        bars = mix(bars, vec2(.048, .024), smoothstep(vec2(.12), vec2(.55), fw));
        c *= 1. - bars;
    }

    float expected = cls == kGlassShop ? 1. : cls == kGlassHome ? .19 : .30;
    lit = mix(lit, expected, smoothstep(.55, 1.7, fw.y));
    return c.x * c.y;
}
