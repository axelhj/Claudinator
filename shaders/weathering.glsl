// Coordinates stay in the owning cell when the floating camera origin moves.
// Face UVs carry local height on facade walls, independent of the building pad.
void weatherFacade(uint code, vec3 local, vec3 normal, float distanceToEye,
                   inout vec3 base, inout float roughness, inout vec3 n) {
    float detail = 1.-smoothstep(68.,155.,distanceToEye);
    if (detail<=0.) return;
    bool roof = normal.y>.46;
    vec3 along = vec3(normal.z,0.,-normal.x);
    vec2 plane = roof ? local.xz : vec2(dot(local,along),local.y);
    vec2 p = plane+vec2(float((code>>8u)&255u),float((code>>16u)&127u));
    if ((code>>24u)==0x5Au) {
        // Stagger the joints of dressed stone. A shallow bevel along each
        // course catches low sunlight without generating individual blocks.
        vec2 size = vec2(.86,.384) + .022 * float((code>>8u)&3u);
        vec2 block = vec2(p.x,plane.y) / size;
        block.x += .5 * mod(floor(block.y),2.);
        vec2 f = fract(block);
        vec2 gap = min(f,1.-f)*size;
        float width = max(.001,distanceToEye*.00072);
        vec2 joint = (1.-smoothstep(vec2(.003),vec2(.014+width),gap)) * (.014/(.014+width));
        float shade = terrainHash(ivec2(floor(block)));
        base *= 1.+detail*((shade-.5)*.135-.39*max(joint.x,joint.y));
        vec2 bevel = sign(f-.5)*joint;
        n = normalize(n+.28*detail*(bevel.x*along+vec3(0,bevel.y,0)));
    } else if ((code&0x800000u)!=0u) {
        // Formwork joints and small colour differences between concrete pours.
        vec2 bay = vec2(2.4,1.2);
        vec2 q = vUv/bay;
        vec2 edge = abs(fract(q+.5)-.5)*bay;
        float width = max(.001,distanceToEye*.0008);
        float seam = 1.-smoothstep(.004,.012+width,min(edge.x,edge.y));
        float panel = terrainHash(ivec2(floor(q))+ivec2(p-plane));
        base *= 1.+detail*((panel-.5)*.084-.36*seam*.014/(.014+width));
    }
    float exposure = float(code&255u)/255.*detail;
    if (exposure<.01 || normal.y<-.46) return;
    float blotch = terrainNoise(p*.47);
    float streak = terrainNoise(p*(roof ? vec2(3.2,1.9) : vec2(5.3,.33)));
    float damp = smoothstep(.47,.85,.66*blotch+.34*streak);
    float grit = (streak-.5)*exposure;
    bool metal = vMaterial==7u || vMaterial==8u;
    if (roof) {
        float tile = terrainHash(ivec2(floor(p*vec2(2.4,3.8))));
        float repair = smoothstep(.77,.94,tile)*smoothstep(.42,.72,blotch);
        base *= 1.+(tile-.5)*.24*exposure;
        base = mix(base,vec3(.16,.145,.12),repair*exposure*.68);
        base *= mix(vec3(1),vec3(.49,.65,.38),exposure*damp);
    } else {
        float splash = 1.-smoothstep(.06,.32+.43*blotch,abs(vUv.y));
        float run = smoothstep(.63,.91,streak)*(.2+.8*blotch);
        base *= mix(vec3(1),vec3(.59,.55,.49),exposure*damp);
        base *= 1.+grit*.12-exposure*(.37*splash+.27*run);
    }
    if ((code&255u)>220u) {
        // Nested scales break paint into irregular islands, with finer
        // exposed edges close to the camera. Leave intact material between.
        float fine = 1.-smoothstep(18.,58.,distanceToEye);
        float grain = fine>0. ? terrainNoise(p*16.) : .5;
        float broken = .52*blotch+.23*streak+.25*terrainNoise(p*2.9)+.19*fine*(grain-.5);
        float loss = smoothstep(.57,.72,broken);
        float lip = smoothstep(.55,.61,broken)*(1.-smoothstep(.61,.67,broken));
        // Old masonry retains the brick bond under mineral deposits.
        // Cladding loses paint, steel oxidizes and shingles gather moss.
        bool brick = vMaterial==3u;
        vec3 under = metal ? vec3(.19,.064,.026) : roof ? vec3(.064,.087,.043) :
                     brick ? base*vec3(.67,.8,.82)+vec3(.055,.049,.036) : vec3(.17,.135,.099);
        base = mix(base,under*(.55+.75*grain),loss*exposure);
        base *= 1.-(brick ? .14 : .33)*lip*exposure;
        roughness += .24*loss*exposure;
        grit += (.77*lip+grain-.5)*fine*exposure;
    }
    roughness = clamp(roughness+.17*damp*exposure+.09*grit,.12,1.);
    n = normalize(n+.054*grit*(roof ? vec3(1,0,.4) : along+vec3(0,.14,0)));
}
