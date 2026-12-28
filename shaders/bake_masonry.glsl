// These finishes are baked once at 512 texels per two metres. Keep the
// noise periodic and put the relief in height so it also reaches the mips.
void castConcrete(inout Surface s, vec2 p, bool brushed) {
    float cloud = fbm(p, brushed ? 6 : 4, 40);
    float aggregate = noise(p, 121, 51);
    float grit = noise(p, 258, 52);
    float pore = smoothstep(.73, .94, .78 * aggregate + .22 * grit);
    float stone = 1. - smoothstep(.08, .27, aggregate);
    vec2 sweep = p + vec2(.007 * cloud, 0.);
    float brush = brushed ? noise(sweep, ivec2(192, 4), 370) - .5 : 0.;
    float tone = .96 + .24 * (cloud - .5) + .21 * (grit - .5) + .09 * brush;
    s.albedo = vec3(.42,.41,.39) * tone * (1. - .41 * pore + .16 * stone);
    s.roughness = .83 + .09 * aggregate + .05 * brush;
    s.height = .00095 * grit + .0007 * brush + .0005 * stone - .0018 * pore;
    s.ao = 1. - .32 * pore;
}

void firedBrick(inout Surface s, vec2 p) {
    // Uneven beds with rounded edges and occasional chips. Move the
    // courses before measuring the joint so both sides share its outline.
    vec2 offset = vec2(noise(p, ivec2(13,9), 61), noise(p, ivec2(6,23), 62)) - .5;
    vec2 local;
    ivec2 unit = bond(mod(p + offset * vec2(.004,.003), kMaterialTile), 9, 26, local);
    vec2 edge = min(local, kMaterialTile / vec2(9,26) - local);
    vec2 corner = .011 - edge;
    float inset = .011 - length(max(corner, 0.)) - min(0.,max(corner.x, corner.y));
    float aggregate = noise(p, 141, 63);
    float chips = smoothstep(.67,.91,noise(p, 84, 64));
    inset -= .0036 * chips + .0013 * (aggregate - .5);
    float brick = smoothstep(.0025,.0085,inset);
    float tone = hash(unit, ivec2(9,26), 60);
    float fine = fbm(p, 84, 70);
    float stria = noise(p + offset * .019, ivec2(22, 157), 65);
    vec3 face = mix(vec3(.28,.08,.045), vec3(.45,.17,.09), tone);
    face *= .71 + .34 * fine + .17 * stria + .11 * aggregate;
    face *= .8 + .2 * smoothstep(.005,.017,inset);
    vec3 mortar = vec3(.42,.40,.37) * (.79 + .42 * aggregate);
    s.albedo = mix(mortar, face, brick);
    s.roughness = mix(.94, .72 + .16 * fine, brick);
    s.height = mix(-.006, .0015 * (tone - .5), brick) + .0013 * fine + .0011 * stria;
    s.ao = mix(.71, 1., brick);
}

void paintedSiding(inout Surface s, vec2 p) {
    float y = p.y * 16. / kMaterialTile;
    float f = fract(y);
    float board = hash(ivec2(0, int(y)), ivec2(1,16), 84);
    float curl = noise(p, ivec2(7,15), 81);
    float drift = noise(p, ivec2(4,5), 82);
    vec2 wood = p + vec2(0., .019 * curl + .031 * drift);
    float grain = noise(wood, ivec2(6,174), 80);
    float grainLine = 1. - smoothstep(.06,.27,grain);
    float lap = smoothstep(.76,1.,f);
    float lip = smoothstep(0.,.067,f);
    s.albedo = vec3(.82) * (.92 + .12 * board + .08 * grain - .09 * drift - .088 * grainLine);
    s.albedo *= 1. - lap * (.22 + .18 * drift);
    s.roughness = .74 + .15 * grain;
    s.height = .014 * lip * (1. - f) + .00085 * grain - .00041 * grainLine;
    s.ao = 1. - .47 * lap;
}
