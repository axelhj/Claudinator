// All dimensions in metres. Only evaluated at a resolved shop window.
// The sign identifies the stock independently of fixture variation.
// Codes 32..35 are the four arched historic shops (historic_merchant.hpp).
float displayEdge(float d, float aa) {
    return 1. - smoothstep(-aa, aa, d);
}
float displayBox(vec2 p, vec2 halfSize) {
    vec2 d = abs(p) - halfSize;
    return max(d.x,d.y);
}

vec3 merchandise(uint kind, uint seed, vec2 face, float aa) {
    // One bay of a shop wall. The shelf pitch and number of columns
    // are chosen so that an entire shelf ends neatly against a stile.
    bool florist = kind == 8u;
    bool bakery = kind == 1u || kind == 16u;
    bool shoe = kind == 14u || kind == 30u;
    bool book = kind == 2u || kind == 18u || kind == 32u || kind == 33u;
    bool gift = kind == 34u, paints = kind == 35u;
    bool pharmacy = kind == 4u || kind == 20u;
    bool fruit = kind == 10u || kind == 13u || kind == 26u || kind == 29u;
    bool bottles = kind == 12u || kind == 28u || kind == 19u || kind == 23u;
    vec2 pitch = vec2(book ? .075 : bakery || shoe ? .45 : fruit ? .15 : .18, florist ? .645 : .43);
    if (florist || gift) pitch.x = .30;
    if (paints) pitch = vec2(.15,.31);
    vec2 ix = floor(face / pitch);
    vec2 p = face - (ix + vec2(.5,0.)) * pitch;
    uint hash = seed ^ (uint(ix.y) * 197u + uint(ix.x));
    float vary = windowRand(hash, 33u);
    float group = windowRand(seed ^ uint(ix.y * 573. + floor(ix.x*.25)), 32u);
    vec3 dye = kFurniture[int((book ? vary : group)*4.)];
    dye = mix(dye,vec3(.88,.52,.11),.78*smoothstep(.71,.91,vary));
    float x = abs(p.x);
    vec3 backing = vec3(.064,.037,.023) * (.6 + .6*smoothstep(.035,.18,p.y));
    vec3 item = dye;
    float d;
    if (bakery) {
        vec2 roundTop = (p - vec2(.0,.052)) * vec2(.60,1.);
        d = length(roundTop) - .106 - .014*vary;
        float cut = abs(fract(10.*p.x - 4.*p.y)-.5);
        float score = displayEdge((cut-.11)*.1,aa) * smoothstep(.08,.14,p.y);
        item = mix(vec3(.48,.16,.022),vec3(1.,.73,.27),score+.44*p.y/.18);
    } else if (fruit || florist) {
        // Baskets of produce, or stems in small clay pots.
        if (florist) {
            float r = length((p - vec2(.0,.33)) * vec2(1.,.71));
            float leaf = displayEdge(r-.119, aa);
            vec2 petal = mod(p+vec2(.045),.09)-.045;
            float bloom = displayEdge(length(petal)-.035,aa)*smoothstep(.31,.43,p.y);
            backing = mix(backing, mix(vec3(.072,.24,.043),dye*1.7,bloom),leaf);
            d = max(x-.068-.135*p.y,p.y-.226);
            item = vec3(.62,.21,.062);
        } else {
            float row = floor(p.y/.116);
            vec2 q = vec2(mod(p.x+.075+.075*row,.15)-.075,mod(p.y,.116)-.060);
            d = max(length(q)-.066,p.y-.228-.095*step(.38,vary));
            item = mix(vec3(.95,.12,.02),vec3(.98,.65,.045),group);
            if (group < .38) item = vec3(.27,.53,.038);
            item *= .62 + .4*smoothstep(-.05,.05,q.y-q.x);
        }
    } else if (gift) {
        float height = .225 + .12*vary;
        d = max(x-.126,p.y-height);
        item = mix(dye,vec3(.69,.08,.037),.28);
        item *= 1. - .34*displayEdge(abs(p.y-height+.045)-.009,aa);
        float ribbon = min(x-.014,abs(p.y-height*.57)-.016);
        item = mix(item,vec3(.99,.74,.36),displayEdge(ribbon,aa));
    } else if (paints) {
        float shoulder = smoothstep(.18,.22,p.y);
        d = max(x-.058+.021*shoulder,p.y-.26);
        item = mix(vec3(.86,.814,.679),dye*1.72,displayEdge(abs(p.y-.127)-.042,aa));
        item = mix(item,vec3(.17,.13,.083),smoothstep(.20,.225,p.y));
    } else if (shoe) {
        float collar = .09 + .104*smoothstep(-.05,.065,p.x) - .11*smoothstep(.056,.097,p.x);
        d = max(x - .158 + .022*smoothstep(.048,.108,p.y), p.y - collar - .04);
        item = mix(dye*1.55,vec3(.91,.83,.68),displayEdge(p.y-.07,aa));
    } else {
        float height = .28 + .111*(book ? vary : group);
        float neck = bottles ? .043*smoothstep(height-.12,height-.08,p.y) : 0.;
        d = max(x-.43*pitch.x+neck,p.y-height);
        float label = abs(p.y-.18) - .045;
        if (book) {
            label = min(abs(p.y-.085),abs(p.y-height+.045))-.008;
        } else if (pharmacy) {
            item = vec3(.92,.9,.82);
            label = abs(p.y-height+.08)-.035;
        } else if (bottles) {
            item = mix(vec3(.098,.16,.028),vec3(.49,.118,.015),group);
        }
        item = mix(item,pharmacy ? vec3(.03,.46,.39) : vec3(.89,.73,.49),displayEdge(label,aa));
    }
    vec3 goods = mix(backing,item*(1.-.78*x/pitch.x),displayEdge(d,aa));
    float rail = min(p.y,mod(face.x,1.8)) - (fruit ? .079 : .033);
    vec3 trim = pharmacy ? vec3(.56,.63,.61) : vec3(.37,.2,.089);
    trim *= .73 + .7*smoothstep(-.024,.0,rail);
    return mix(goods,trim,displayEdge(rail,aa));
}

// Framed charts and small atelier prints above shelves of atlases or paint.
vec3 historicPrint(uint kind, uint seed, vec2 face, float aa) {
    vec2 span = vec2(1.02,.845);
    vec2 slot = floor(face/span);
    vec2 q = face-(slot+.5)*span;
    float variant = windowRand(seed ^ uint(slot.x+13.*slot.y), 72u);
    float edge = displayBox(q,vec2(.454,.363));
    vec3 wall = vec3(.155,.108,.073);
    vec3 moulding = mix(vec3(.42,.197,.082),vec3(.74,.492,.19),variant);
    vec3 board = mix(wall,moulding,displayEdge(edge,aa));
    board = mix(board,vec3(.95,.878,.699),displayEdge(edge+.032,aa));
    vec3 scene;
    vec2 p = q*vec2(1.,1.24);
    if (kind == 33u) {
        // A coastal atlas with a graticule, red road and printed towns.
        float coast = p.x+.144*sin(7.*p.y+5.*variant)+.038*sin(24.*p.y);
        scene = mix(vec3(.087,.421,.523),vec3(.94,.789,.504),displayEdge(coast-.05,aa));
        scene = mix(scene,vec3(.361,.51,.23),displayEdge(coast+.029,aa));
        vec2 ticks = abs(fract(7.*p+.5)-.5)/7.;
        scene *= 1.-.33*displayEdge(min(ticks.x,ticks.y)-.004,aa);
        float route = p.x+.20+.067*sin(9.*p.y+variant);
        scene = mix(scene,vec3(.91,.17,.046),displayEdge(abs(route)-.012,aa));
        float town = length(vec2(route,mod(p.y+.1,.205)-.103));
        scene = mix(scene,vec3(.15,.043,.027),displayEdge(town-.027,aa));
    } else {
        vec3 sky = mix(vec3(.055,.38,.55),vec3(.968,.515,.178),variant);
        scene = mix(sky,vec3(.981,.875,.434),displayEdge(length(p-vec2(.188,.162))-.093,aa));
        float hills = p.y+.061+.128*sin(p.x*7.+variant*4.);
        scene = mix(scene,vec3(.195,.21,.286),displayEdge(hills,aa));
        float nearHill = p.y+.185-.08*sin(p.x*7.+variant);
        scene = mix(scene,vec3(.067,.118,.089),displayEdge(nearHill,aa));
    }
    return mix(board,scene,displayEdge(edge+.074,aa));
}

vec3 garments(uint seed, vec2 face, float aa) {
    float panel = floor(face.x/.49);
    vec2 q = vec2(face.x - panel*.49 - .245, face.y - 1.93);
    float x = abs(q.x);
    float width = .145 + .065 * smoothstep(-.36,-.28,q.y);
    float d = max(max(x-width, q.y + .45*x), -.74-q.y);
    vec3 cloth = kFurniture[int(windowRand(seed ^ uint(panel),41u)*4.)] * 1.45;
    cloth *= .96 + .18*cos(q.x*61.);
    cloth = mix(cloth,vec3(.92,.81,.62),displayEdge(abs(x + .42*q.y)-.018,aa));
    float bar = min(abs(q.y-.095)-.022,displayBox(q-vec2(.0,.03),vec2(.011,.059)));
    vec3 rail = mix(vec3(.17,.13,.099),vec3(.69,.61,.41),displayEdge(bar,aa));
    return mix(rail,cloth,displayEdge(d,aa));
}
