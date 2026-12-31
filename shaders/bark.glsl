                                                                                      
float barkHash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float barkHeight(vec2 p, uint kind) {
    float grain = sin(p.x * 91.0 + 2.0 * sin(p.y * 11.0) + sin(p.y * 37.0));
    if (kind == 2u) {
        float ring = pow(.5 + .5 * cos(p.y * 42.6 + .52 * sin(p.x * 12.0+p.y*4.2)), 5.0);
        return .0048 * ring + .0013 * grain + .001 * sin(p.x * 190.0 + p.y * 41.0);
    }
    vec2 cell = vec2(p.x * (kind == 1u ? 11.0 : 35.0), p.y * (kind == 1u ? 8.0 : 8.0));
    cell.x += .09 * sin(p.y * 9.0);
    cell.y += .35 * sin(p.x * 22.0);
    vec2 f = fract(cell);
    float crack = smoothstep(.015, .16, min(min(f.x, 1-f.x), min(f.y, 1-f.y)));
    return .006 * crack * (.6 + .4 * barkHash(floor(cell))) + .002 * grain;
}
void barkLook(uint kind, vec2 uv, vec3 position, vec3 normal,
              inout vec3 base, inout vec3 n, inout float ao) {
    float close = float((kind>>8u)&255u)/255.;
    kind &= 255u;
    float h = barkHeight(uv, kind), e = .0015;
    float detail = 1 - smoothstep(.015, .08, max(length(dFdx(uv)), length(dFdy(uv))));
    // Keep the coarse pigment but avoid four height evaluations once
    // the footprint has completely filtered out the bark relief.
    vec2 slope=vec2(0.);
    if (detail>0.)
        slope = vec2(barkHeight(uv + vec2(e, 0), kind) - barkHeight(uv - vec2(e, 0), kind),
                     barkHeight(uv + vec2(0, e), kind) - barkHeight(uv - vec2(0, e), kind)) / (2*e);
    if (detail>0. && close>0. && kind!=2u) {
        vec2 p=uv*vec2(kind==1u ? 14. : 23.,kind==1u ? 6. : 3.);
        p.x+=1.2*terrainNoise(p*.47)+.32*terrainNoise(p*1.14);
        vec3 ridge=reliefNoise(p);
        float grain=terrainNoise(p*vec2(4.,5.));
        float crevice=1.-smoothstep(.18,.48,.5+ridge.z+.22*(grain-.5));
        float plate=.008+.005*ridge.z+.010*(grain-.5)-.006*crevice;
        h=mix(h,plate,.91*close*detail);
        slope=mix(slope,vec2(.91,.42)*ridge.xy,.82*close*detail);
    }
    n = normalize(cotangentFrame(normal, position, uv) * normalize(vec3(-slope * detail * .65, 1)));
    vec3 dark = kind == 2u ? vec3(.16,.12,.075) : kind == 1u ? vec3(.10,.065,.035) : vec3(.18,.14,.10);
    vec3 light = kind == 2u ? vec3(.40,.31,.19) : kind == 1u ? vec3(.32,.23,.14) : vec3(.45,.35,.23);
    base = vColor * mix(dark, light, clamp(h / .014, 0, 1));
    ao = mix(.70, 1.0, clamp(h / .012, 0, 1));
}
