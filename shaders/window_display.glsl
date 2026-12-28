// Front bays carry the index of the sign above them. Match dining
// counters, service desks and stocked shelves to the business.
const uint kCounter = 0u, kShelf = 1u, kDesk = 2u;

uint shopStyle(uint room) {
    // The two localised name lists have the same order of businesses.
    uint category = (room >> 1u) & 15u;
    if (category <= 1u || category == 3u || category == 6u || category == 9u || category == 12u) return kCounter;
    if (category == 5u || category == 11u || category >= 14u) return kDesk;
    return kShelf;
}

// Use room coordinates throughout. Interior features continue across the
// mullions of an office strip, and shelves stay fixed when the viewer moves.
vec3 shopShelves(uint room, vec2 position, float pixel) {
    vec2 rows = position / vec2(.18, .43);
    uvec2 cell = uvec2(floor(max(rows, vec2(0))));
    vec2 local = fract(rows);
    uint group = room ^ (cell.x / 3u + cell.y * 137u);
    float style = windowRand(group, 31u);
    vec3 paint = kFurniture[int(windowRand(group, 32u) * 4.)] * 1.36;
    paint = mix(paint, vec3(.87,.64,.26), smoothstep(.61,.91,style));
    float high = .56 + .30 * style + .1 * windowRand(group ^ (cell.x * 479u), 33u);
    float x = abs(local.x - .5);
    float shoulder = style > .5 ? 0. : smoothstep(high-.22, high-.12, local.y);
    float side = x - (.43 - .23 * shoulder);
    float edge = max(side * .18, (local.y - high) * .43);
    float aa = max(.002, pixel * .7);
    float item = 1. - smoothstep(-aa, aa, edge);
    float band = 1. - smoothstep(.025-aa, .025+aa, abs(local.y-.32) * .43);
    paint = mix(paint, vec3(.87,.81,.65), .72 * band);
    vec3 stock = mix(vec3(.085,.062,.043), paint * (1.-.55*x), item);
    float rail = min(local.y * .43, .18 * mod(rows.x, 9.));
    vec3 timber = mix(vec3(.64,.42,.23), vec3(.26,.17,.1), smoothstep(.002,.027,rail));
    vec3 shelf = mix(timber, stock, smoothstep(.032-aa, .032+aa, rail));
    return mix(shelf, vec3(.37,.292,.22), smoothstep(.028,.12,pixel));
}

vec3 roomFinish(uint cls, uint room, uint style, vec2 face, float extent, float aa,
                bool furniture, float fh, vec3 albedo) {
    if (style == kShelf) {
        float top = 2.19 + .43 * step(.5, windowRand(room, 35u));
        float shelf = min(min(face.x, extent - face.x) - .35, top - face.y);
        float amount = furniture ? 1. : smoothstep(-aa,aa,shelf);
        if (amount > 0.) {
            vec3 stock = shopShelves(room ^ (furniture ? 0x36u : 0u), face, aa);
            albedo = mix(albedo, stock, amount);
        }
    } else if (furniture && cls == kGlassShop) {
        // Countertop, dark kick plate and vertical timber facing.
        float joint = abs(fract(face.x / .19 + .5) - .5) * .19;
        albedo = style == kDesk ? vec3(.32,.33,.31) : vec3(.41,.21,.095);
        albedo *= .83 + .17 * smoothstep(.007-aa,.007+aa,joint);
        albedo = mix(albedo, vec3(.78,.68,.51), smoothstep(fh-.08-aa,fh-.08+aa,face.y));
    } else if (!furniture && cls == kGlassShop && style == kCounter) {
        // Dark menu with a timber frame and ruled rows of chalk lettering.
        vec2 q = face - vec2(.5*extent, 1.98);
        vec2 d = abs(q) - vec2(min(1.,.34*extent),.56);
        float outer = max(d.x, d.y);
        float row = floor(q.y * 8. + 5.);
        float width = min(.83, .28 * extent) * (.47 + .53 * windowRand(room, uint(max(row, 0.))));
        float ink = abs(fract(q.y * 8.)-.5)*.125;
        float line = 1.-smoothstep(.012-aa,.012+aa, max(ink, abs(q.x)-width));
        vec3 lettering = mix(vec3(.032,.086,.063), vec3(.72,.64,.41), line*(1.-smoothstep(.02,.13,aa)));
        vec3 menu = mix(lettering, vec3(.39,.21,.105), smoothstep(-.06-aa,-.06+aa,outer));
        albedo = mix(albedo, menu, 1.-smoothstep(-aa,aa,outer));
        albedo *= .59 + .41*smoothstep(1.-aa,1.+aa,face.y);
    } else if (!furniture && aa < .14) {
        float palette = windowRand(room,36u);
        vec2 q = face - vec2(.5*extent, 1.55);
        vec2 d = abs(q) - vec2(.55+.26*palette,.52-.15*palette);
        float outer = max(d.x,d.y);
        vec3 ink = mix(vec3(.72,.49,.35),vec3(.39,.66,.74),palette);
        vec3 print = mix(vec3(.13,.21,.23),ink,smoothstep(-aa,aa,q.y-.1*sin(6.*q.x+5.*palette)));
        print = mix(print, vec3(.87,.78,.62), smoothstep(-.1-aa,-.1+aa,outer));
        print = mix(print, vec3(.23,.14,.08), smoothstep(-.04-aa,-.04+aa,outer));
        albedo = mix(albedo,print,(1.-smoothstep(-aa,aa,outer))*(1.-smoothstep(.06,.14,aa)));
    }
    albedo *= .71 + .29 * smoothstep(.04,.18,face.y);
    return albedo;
}
