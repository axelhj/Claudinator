// Bake a repeating 3.2 m patch. Two independent scatters overlap, with
// neighbours wrapped before hashing so a clipped leaf continues on the
// opposite edge. The close camera pays only for filtered texture lookups.
void scatterLitter(vec2 uv, int cells, int seed, inout vec3 leaf, inout vec2 slope) {
    vec2 g = uv * float(cells);
    ivec2 base = ivec2(floor(g)), period = ivec2(cells);
    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
        ivec2 c = base + ivec2(i,j);
        vec2 delta = g - vec2(c) - vec2(hash(c,period,seed), hash(c,period,seed+1));
        if (dot(delta,delta) > .67) continue;
        float angle = 2.*PI * hash(c,period,seed+2);
        vec2 axis = vec2(cos(angle),sin(angle)), side = vec2(-axis.y,axis.x);
        float size = .30 + .29 * hash(c,period,seed+3);
        float shape = hash(c,period,seed+4);
        vec2 p = vec2(dot(delta,axis),dot(delta,side)) / (size * vec2(1.,.34+.31*shape));
        p.y += .21 * (p.x*p.x-.35);
        float lobes = shape>.5 ? .86 + .15*cos(10.*p.x) : .98 + .04*sin(32.*p.x);
        float edge = abs(p.y) - lobes*pow(max(0.,1.-p.x*p.x),.76)*(.96-.22*p.x);
        float body = 1.-smoothstep(-.06,.06,max(edge,abs(p.x)-1.));
        float stem = 1.-smoothstep(.04,.11,max(abs(p.y),abs(p.x+1.01)-.25));
        float mask = max(body,stem);
        if (mask<=0.) continue;
        float rib = 1.-smoothstep(.025,.11,abs(p.y));
        float veins = abs(fract(4.*p.x - 1.1*abs(p.y) + .5)-.5);
        float fold = .16*abs(p.y) + .12*p.y;
        float shade = .41 + fold + .20*rib + .10*(1.-smoothstep(.01,.14,veins));
        float hue = hash(c,period,seed+5);
        leaf.xy = mix(leaf.xy,vec2(shade,hue),mask);
        leaf.z += (1.-leaf.z)*mask;
        slope = mix(slope, axis*(.09*p.x) - side*(.19*sign(p.y)+.08*p.y),mask);
    }
}

float mossHeight(vec2 p) {
    float tuft = noise(p,24,410);
    float buds = noise(p,63,411);
    float fibre = noise(p,178,412);
    return .45*smoothstep(.15,.80,tuft) + .32*buds + .23*fibre;
}

void bakeFloor(vec2 p) {
    float e = kMaterialTile / float(uSize);
    vec2 dx = vec2(e,0.), dy = dx.yx;
    vec2 moss = vec2(mossHeight(p-dx)-mossHeight(p+dx), mossHeight(p-dy)-mossHeight(p+dy));
    vec3 leaf = vec3(.5,.5,0.);
    vec2 slope = vec2(0.);
    scatterLitter(p/kMaterialTile,18,430,leaf,slope);
    scatterLitter(p/kMaterialTile,23,440,leaf,slope);
    // Keep both height gradients independent when the two materials mix.
    oAlbedo = vec4(mossHeight(p),leaf);
    oDetail = .5 + .5*vec4(moss*1.35,slope);
}
