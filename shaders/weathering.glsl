// Coordinates are local to the building's owning cell, so changing the
// floating camera origin never slides a stain along the wall.
void weatherFacade(uint code, vec3 local, vec3 normal, float distanceToEye,
                   inout vec3 base, inout float roughness, inout vec3 n) {
    float exposure = float(code & 255u)/255. * (1.-smoothstep(68.,155.,distanceToEye));
    if (exposure<.01) return;
    bool roof = normal.y>.46;
    vec2 plane = roof ? local.xz : vec2(dot(local.xz,vec2(normal.z,-normal.x)),local.y);
    vec2 p = plane+vec2(float((code>>8u)&255u),float((code>>16u)&255u));
    float patchiness = terrainNoise(p*.47);
    float streak = terrainNoise(p*(roof ? vec2(3.2,1.9) : vec2(5.3,.33)));
    float damp = smoothstep(.47,.85,.66*patchiness+.34*streak);
    float grit = (streak-.5)*exposure;
    if (roof) {
        float tile = terrainHash(ivec2(floor(p*vec2(2.4,3.8))));
        float repair = smoothstep(.77,.94,tile)*smoothstep(.42,.72,patchiness);
        base *= 1.+(tile-.5)*.24*exposure;
        base = mix(base,vec3(.16,.145,.12),repair*exposure*.68);
        base *= mix(vec3(1),vec3(.49,.65,.38),exposure*damp);
    } else {
        base *= mix(vec3(1),vec3(.63,.59,.53),exposure*damp);
        base *= 1.+grit*.12;
    }
    roughness = clamp(roughness + .17*damp*exposure + .09*grit,.12,1.);
    n = normalize(n+.054*grit*(roof ? vec3(1,0,.4) : vec3(normal.z,.14,-normal.x)));
}
