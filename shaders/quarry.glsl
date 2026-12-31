// Ground UVs here carry the degree of exposure and the proportion
// covered by loose gravel. Interpolate both before applying a chipped
// edge, so neither the ramp nor the yard traces the terrain triangles.
vec2 quarryMasks(vec2 mask,float jitter,float slope) {
    float cut = smoothstep(.08,.92, mask.x + jitter * (4.*mask.x*(1.-mask.x)));
    float fines = smoothstep(.02,.85,mask.y+.58*jitter) * (1.-.94*slope);
    return vec2(cut,fines);
}

void quarryFinish(inout TerrainSurface t, vec3 up, vec2 mask) {
    vec3 pos = vWorldPos;
    vec2 local = pos.xz;
    float span = max(length(dFdx(pos)), length(dFdy(pos)));
    float flecks = groundNoise(local,ivec2(9,4),9,vec2(0),span);
    float stains = groundNoise(local,ivec2(5,-3),32,vec2(0),span*.18);
    float jitter = .23*(flecks-.5) + .28*(stains-.5);
    float slope = 1.-smoothstep(.72,.95,up.y);
    vec2 k = quarryMasks(mask,jitter,slope);
    float cut = k.x, fines = k.y;
    vec2 uv = local/kMaterialTile;
    vec3 gravel = vec3(uv,float(kDirtTrackMaterial));
    vec3 stone = vec3(uv,float(kRockLayer));
    vec4 rubble = texture(uAlbedo,gravel);
    vec4 face = texture(uAlbedo,stone);
    vec4 detail = mix(texture(uDetail,stone),texture(uDetail,gravel),fines);
    vec3 n = normalize(cotangentFrame(up,pos,local)*tangentNormal(detail));

    // Exposed, tilted seams in the cut. Filter them out from the air.
    float slab = groundNoise(local,ivec2(3,4),96,vec2(0),span/19.);
    float stratum = pos.y + .85*slab + .21*stains;
    float bands = sin(stratum*1.72) + .56*sin(stratum*3.1+.36);
    float vein = 1.-smoothstep(.04,.44,abs(bands+.46));
    float resolve = 1.-smoothstep(.12,1.,fwidth(stratum));
    float rust = clamp(.31 + .34*slab + .16*bands*resolve,0.,1.);
    vec3 layers = mix(vec3(.39,.42,.45),vec3(.86,.67,.52),rust);
    face.rgb *= layers * (1.-.27*vein*resolve) * (1.-.13*slope);
    rubble.rgb *= vec3(.96,.96,1.04);
    vec3 base = mix(face.rgb,rubble.rgb,fines) * (.78+.35*stains+.12*flecks);

    float settle = smoothstep(.47,.91,up.y+.18*jitter);
    float snow = uWeather.x * settle * (1.-.25*fines);
    base = mix(base,vec3(.66,.71,.76)*(.85+.26*slab),snow);
    t.albedo = mix(t.albedo,base,cut);
    t.roughness = mix(t.roughness,.93,cut);
    t.occlusion = mix(t.occlusion,detail.b,cut);
    t.n = normalize(mix(t.n,mix(n,up,.46*snow),cut));
}
