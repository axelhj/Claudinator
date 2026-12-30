// Ground only, before snow settles and before the distant canopy takes over.
// The same density grid drives stems, shed leaves and moss at each cell edge.
void forestFloor(inout TerrainSurface t, vec2 local, mat3 frame, vec2 dx, vec2 dy,
                 float mask, float pine, float damp, float drifts, float clump, float grain) {
    if (mask <= .001) return;
    float autumn = smoothstep(1.48,1.76,uForestTone.r);
    float bare = 1.-smoothstep(.75,.90,uForestTone.a);
    float span = max(length(dx),length(dy));
    float detail = 1.-smoothstep(.044,.16,span);
    vec4 pattern = vec4(.50,.50,.50,.40);
    vec2 rise = vec2(0.), curl = vec2(0.);
    if (detail > 0.) {
        const mat2 turn = mat2(.8,.6,-.6,.8);
        // Offsets break up the repeat across the stand. Use the unwarped
        // footprint for stable mip selection even in a patch of mixed trees.
        // A 16 m translation rotates to exactly four and three repeats.
        // Reduce the origin first to keep sub-centimetre veins stable.
        vec2 world = local + mod(uRenderOrigin,16.);
        vec2 uv = (turn * world + vec2(drifts,clump)*.88) / 3.2;
        vec2 u = turn * dx / 3.2, v = turn * dy / 3.2;
        vec3 tile = vec3(uv,34.);
        pattern = mix(pattern,textureGrad(uAlbedo,tile,u,v),detail);
        vec4 bump = (textureGrad(uDetail,tile,u,v)*2.-1.) * detail;
        rise = transpose(turn)*bump.xy;
        curl = transpose(turn)*bump.zw;
    }

    // Damp cushions break into hummocks over darker decomposing needles.
    float hummock = .34*damp + .21*clump + .18*grain + .27*pattern.r;
    float moss = smoothstep(.29,.54,hummock) * mix(.18,1.,pine);
    vec3 velvet = mix(vec3(.033,.073,.018),vec3(.143,.205,.038),smoothstep(.19,.85,pattern.r));
    velvet *= (.84+.28*grain) * (1.-.24*bare);
    vec3 soil = vec3(.141,.094,.051)*(.68+.36*pattern.r+.35*grain);
    vec3 floorTone = mix(soil,velvet,moss);
    // Keep weeds and the original meadow colour between leaf drifts.
    float clearing = (1.-pine)*(.17+.37*smoothstep(.35,.76,clump));
    floorTone = mix(floorTone,t.albedo,clearing);

    // In autumn connected drifts spread out from the patches of older litter.
    float fallen = .46*drifts + .29*grain + .25*clump + .21*autumn + .11*bare;
    float drift = smoothstep(.36,.60,fallen) * (1.-.92*pine);
    vec3 ochre = mix(vec3(.079,.029,.010),vec3(.32,.174,.046),pattern.b);
    vec3 fresh = mix(vec3(.25,.055,.011),vec3(.54,.32,.061),smoothstep(.09,.92,pattern.b));
    vec3 leaf = mix(ochre,fresh,.88*autumn) * (.44+1.16*pattern.g) * (1.-.26*bare);
    float cover = drift * pattern.a;
    float needles=pine*detail*(1.-pattern.a)*smoothstep(.535,.89,pattern.g);
    vec3 husk=mix(vec3(.139,.063,.021),vec3(.39,.21,.062),grain);
    floorTone=mix(floorTone,husk,needles*(1.-.53*moss));
    vec2 tilt = mix(moss * rise,curl,max(cover,needles));
    vec3 n = frame * vec3(tilt,sqrt(max(.0,1.-dot(tilt,tilt))));
    t.albedo = mix(t.albedo,mix(floorTone,leaf,cover),mask);
    t.n = normalize(mix(t.n,n,mask*detail));
    t.roughness = mix(t.roughness,.98-.19*cover,mask);
    t.occlusion *= 1.-mask*(.13-.11*pattern.r);
}
