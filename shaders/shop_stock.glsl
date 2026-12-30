// All dimensions in metres. Only evaluated at a resolved shop window.
// The first five bits above the presence flag carry the actual sign index.
// Keep this separate from shelves' independent room and fixture seeds.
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
    bool book = kind == 2u || kind == 18u;
    bool pharmacy = kind == 4u || kind == 20u;
    bool fruit = kind == 10u || kind == 13u || kind == 26u || kind == 29u;
    bool bottles = kind == 12u || kind == 28u || kind == 19u || kind == 23u;
    vec2 pitch = vec2(book ? .075 : bakery || shoe ? .45 : fruit ? .15 : .18, florist ? .645 : .43);
    if (florist) pitch.x = .30;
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
