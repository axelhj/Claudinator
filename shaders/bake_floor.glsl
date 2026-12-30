// Three overlapping leaf scatters over a recurring 3.2 m tile. The radius
// includes the petiole, so one jittered candidate per layer suffices.
void scatterLitter(vec2 uv, int cells, int seed, inout vec3 leaf, inout vec2 slope) {
    vec2 g = uv * float(cells) + float(seed) * vec2(.37,.73);
    ivec2 c = ivec2(floor(g)) % cells;
    uint id = mixBits(uint(c.x + cells*c.y) + uint(seed)*1597334677u);
    vec4 random = unpackUnorm4x8(id);
    float size = .22 + .18 * random.x;
    vec2 delta = fract(g) - .5 + (.5-1.25*size)*(random.yz*2.-1.);
    float angle = 2.*PI * random.w;
    vec2 axis = vec2(cos(angle),sin(angle)), side = vec2(-axis.y,axis.x);
    vec2 style = unpackUnorm4x8(mixBits(id)).xy;
    float shape = style.x;
    vec2 p = vec2(dot(delta,axis),dot(delta,side)) / (size * vec2(1.,.34+.31*shape));
    p.y += .21 * (p.x*p.x-.35);
    float lobes = shape>.5 ? .86 + .15*cos(10.*p.x) : .98 + .04*sin(32.*p.x);
    float edge = abs(p.y) - lobes*pow(max(0.,1.-p.x*p.x),.76)*(.96-.22*p.x);
    float body = 1.-smoothstep(-.06,.06,max(edge,abs(p.x)-1.));
    float stem = 1.-smoothstep(.04,.11,max(abs(p.y),abs(p.x+.94)-.18));
    float mask = max(body,stem);
    if (mask<=0.) return;
    float rib = 1.-smoothstep(.025,.11,abs(p.y));
    float veins = abs(fract(4.*p.x - 1.1*abs(p.y) + .5)-.5);
    float fold = .16*abs(p.y) + .12*p.y;
    float shade = .41 + fold + .20*rib + .10*(1.-smoothstep(.01,.14,veins));
    float hue = style.y;
    leaf.xy = mix(leaf.xy,vec2(shade,hue),mask);
    leaf.z += (1.-leaf.z)*mask;
    slope = mix(slope, axis*(.09*p.x) - side*(.19*sign(p.y)+.08*p.y),mask);
}

// Value and analytic gradient of a smooth periodic noise octave. A mask
// with power-of-two periods handles wrapped corners without division.
vec3 cushion(vec2 uv, int cells, uint salt) {
    vec2 g = uv * float(cells), f = fract(g);
    ivec2 c = ivec2(floor(g));
    ivec4 xz = ivec4(c,c+1) & (cells-1);
    uvec4 h = uvec4(xz.xzxz + xz.yyww*cells) + salt;
    h = (h ^ (h>>16)) * 0x7feb352du;
    h = (h ^ (h>>15)) * 0x846ca68bu;
    vec4 v = vec4(h) / 4294967296.;
    vec2 w = f*f*(3.-2.*f);
    vec2 d = vec2(mix(v.y-v.x,v.w-v.z,w.y),mix(v.z-v.x,v.w-v.y,w.x));
    float value = mix(mix(v.x,v.y,w.x),mix(v.z,v.w,w.x),w.y);
    return vec3(6.*f*(1.-f)*d * float(cells)/float(uSize),value);
}

// Short fans of dry needles in the gaps between shed leaves. Encode
// the ridge in the otherwise unused shade and slope of an empty texel.
void scatterNeedles(vec2 uv,int cells,uint seed,inout vec3 leaf,inout vec2 slope) {
    vec2 g=uv*float(cells)+vec2(.17,.61)*float(seed);
    ivec2 c=ivec2(floor(g))%cells;
    uint id=mixBits(uint(c.x+cells*c.y)+seed*1597334677u);
    vec4 r=unpackUnorm4x8(id);
    float angle=2.*PI*r.x;
    vec2 axis=vec2(cos(angle),sin(angle)),side=vec2(-axis.y,axis.x);
    vec2 q=fract(g)-.5+.18*(r.yz-.5);
    float x=dot(q,axis), y=dot(q,side);
    float u=.5+x/(.53+.22*r.w);
    float bend=y+.19*x*x;
    float fork=bend-(.19*u+.018)*u;
    float d=abs(bend)<abs(fork) ? bend : fork;
    float mask=(1.-smoothstep(.007,.041,abs(d)))*smoothstep(.0,.09,min(u,1.-u));
    leaf.x=max(leaf.x,.5+.49*mask);
    slope=mix(slope,side*sign(d)*.31,mask);
}

void bakeFloor(vec2 p) {
    vec2 uv = p/kMaterialTile;
    vec3 moss = .41*cushion(uv,32,413u) + .32*cushion(uv,64,7013u)
                + .27*cushion(uv,256,27491u);
    vec3 leaf = vec3(.5,.5,0.);
    vec2 slope = vec2(0.);
    scatterLitter(uv,13,431,leaf,slope);
    scatterLitter(uv,19,449,leaf,slope);
    scatterLitter(uv,24,459,leaf,slope);
    if (leaf.z<.01) {
        scatterNeedles(uv,24,71u,leaf,slope);
        scatterNeedles(uv,29,79u,leaf,slope);
        scatterNeedles(uv,35,83u,leaf,slope);
    }
    oAlbedo = vec4(moss.z,leaf);
    oDetail = .5 + .5*vec4(moss.xy*-2.1,slope);
}
