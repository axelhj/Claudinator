// The front bays carry the index of the sign above them. Match the
// fixtures and stock to the business, preserving the office strip logic.
#include "shop_stock.glsl"
const uint kCounter = 0u, kShelf = 1u, kDesk = 2u;

uint shopStock(uint room) {
    if ((room & 0x1f8u) == 0x1f8u) return 32u + ((room >> 1u) & 3u);
    return (room >> 1u) & 31u;
}

uint shopStyle(uint room) {
    uint kind = shopStock(room);
    if (kind == 5u || kind == 15u || kind == 31u || kind == 11u || kind == 21u || kind == 27u) return kDesk;
    if (kind == 0u || kind == 3u || kind == 6u || kind == 9u || kind == 17u ||
        kind == 22u || kind == 25u || kind == 12u || kind == 28u) return kCounter;
    return kShelf;
}

vec3 serviceWall(uint kind, vec2 face, float extent, float aa, vec3 albedo) {
    vec2 p = face - vec2(.5*extent,1.92);
    if (kind == 5u) {
        // Tall mirrors with a header of warm vanity bulbs.
        p.x = mod(p.x+.7,1.4) - .7;
        float frame = displayBox(p,vec2(.51,.68));
        float stripe = smoothstep(-.22,.19,p.y-.72*p.x);
        vec3 mirror = mix(vec3(.18,.24,.25),vec3(.62,.75,.74),stripe);
        float b = length(vec2(mod(p.x+.1,.20)-.1,p.y-.655));
        vec3 bulbs = vec3(2.5,1.75,.93)*displayEdge(b-.045,aa);
        vec3 trim = mix(vec3(.26,.116,.031),mirror,displayEdge(frame+.065,aa));
        return mix(albedo,trim,displayEdge(frame,aa)) + bulbs;
    }
    // A teller wall has a dark panel with brass trim and a station clock.
    float blue = displayEdge(abs(p.y)-.66,aa);
    vec3 panelling = mix(albedo,vec3(.023,.078,.115),blue);
    panelling = mix(panelling,vec3(.78,.54,.19),displayEdge(abs(abs(p.y)-.62)-.019,aa));
    p.y -= .06;
    float r = length(p);
    vec3 clockFace = mix(vec3(.78,.54,.19),vec3(.97,.94,.79),displayEdge(r-.287,aa));
    float minute = displayBox(p-vec2(.0,.102),vec2(.013,.126));
    float hour = displayBox(p-vec2(-.059,.0),vec2(.084,.016));
    clockFace = mix(clockFace,vec3(.034),displayEdge(min(minute,hour),aa));
    return mix(panelling,clockFace,displayEdge(r-.32,aa));
}

vec3 roomFinish(uint cls, uint room, uint style, vec2 face, float extent, float aa,
                bool furniture, bool rear, float fh, vec3 albedo) {
    uint kind = shopStock(room);
    bool shop = cls == kGlassShop;
    if (style == kShelf || (!furniture && shop && (kind == 12u || kind == 28u))) {
        float top = 2.19 + .43 * step(.5, windowRand(room, 35u));
        float shelf = min(min(face.x, extent - face.x) - .35, top - face.y);
        float amount = furniture ? 1. : smoothstep(-aa,aa,shelf);
        if (amount > 0.) {
            vec3 stock = vec3(.34,.26,.18);
            if (aa < .105) {
                uint seed = room ^ (furniture ? 0x36u : 0u);
                bool prints = !furniture && (kind == 33u || kind == 35u) && face.y > .48;
                vec3 goods;
                if (prints) goods = historicPrint(kind,seed,max(face-vec2(.35,.48),vec2(0.)),aa*.73);
                else goods = merchandise(kind,seed,max(face,vec2(0.)),aa*.73);
                stock = mix(goods,stock,smoothstep(.03,.105,aa));
            }
            albedo = mix(albedo, stock, amount);
        }
    } else if (shop && !furniture && style == kDesk) {
        if (kind == 11u || kind == 21u || kind == 27u) {
            float edge = min(min(face.x,extent-face.x)-.24,2.38-face.y);
            albedo = mix(albedo,garments(room,face,aa),smoothstep(-aa,aa,edge));
        } else if (rear || kind == 5u) {
            albedo = serviceWall(kind, face, extent, aa, albedo);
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
