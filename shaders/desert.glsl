// Match the CPU dune axis. Break the fine transverse ridges into shorter
// runs, fading them before their spacing drops below the pixel footprint.
TerrainSurface desertSurface(vec3 pos,vec3 normal,vec2 world,float span,float paved,float moist) {
    vec2 axis=vec2(.8,.6);
    vec2 q=vec2(dot(world,axis),dot(world,vec2(-.6,.8)));
    float broad=terrainNoise(q/vec2(156.,82.),span/82.);
    float streak=terrainNoise((q+23.*broad)/vec2(6.7,31.),span/6.7);
    float fleck=terrainNoise(q/.72,span/.72);
    float windPatch=terrainNoise(q/vec2(3.2,1.3),span/1.3);
    vec2 uv=pos.xz/kMaterialTile;
    vec4 sand=texture(uAlbedo,vec3(uv,float(kSandLayer)));
    vec4 grain=texture(uDetail,vec3(uv,float(kSandLayer)));
    vec4 stone=texture(uAlbedo,vec3(uv,float(kRockLayer)));
    float dry=clamp(.15+.45*broad+.33*streak+.1*fleck,0.,1.);
    vec3 dust=mix(vec3(.34,.146,.056),vec3(.79,.481,.204),dry);
    float heat=smoothstep(.15,.83,terrainNoise(world/1090.,span/1090.));
    dust*=mix(vec3(1.,.86,.8),vec3(1.02,1.12,1.24),heat);
    // Finer pale grains ride over the ridge. The sheltered lee deposits
    // are coarser and darker, even with the sun directly overhead.
    float lee=smoothstep(.04,.31,dot(normal.xz,axis)+.037*(streak-.5));
    float sweep=terrainNoise(q/vec2(31.,104.)+vec2(.31*broad,0.),span/31.);
    dust*=mix(vec3(1.),vec3(.68,.56,.47),lee)*(.82+.34*sweep);
    float rock=smoothstep(.077,.25,1.-normal.y+.055*(streak-.5)+.043*(fleck-.5));
    rock=max(rock,.81*smoothstep(220.,730.,pos.y+120.*(broad-.5)));
    float bed=pos.y/3.6+.47*broad+.19*streak+.018*q.y;
    float stripe=sin(6.283*bed)*(1.-smoothstep(.085,.42,fwidth(bed)));
    vec3 sandstone=mix(vec3(.205,.092,.044),vec3(.415,.251,.139),broad+.10*stripe);
    sandstone*=.66+1.6*luma(stone.rgb)+.15*windPatch;
    float wind=q.x*4.25+.84*windPatch+.46*streak+.16*fleck;
    float ripples=(1.-rock)*(1.-smoothstep(.026,.092,span))*(.36+.64*windPatch);
    float ripple=cos(6.283*wind);
    dust*=.68+.54*luma(sand.rgb)+.08*ripple*ripples;
    float wet=1.-smoothstep(.05,.82,pos.y+.21*(windPatch-.5));
    vec3 sandflat=dust*mix(1.,.52,wet);
    vec3 green=mix(vec3(.079,.129,.036),vec3(.281,.31,.086),streak);
    float fringe=smoothstep(.16,.83,moist+.44*(windPatch-.5)+.52*(streak-.5)+.49*(broad-.5));
    green*=.71+.56*fleck;
    TerrainSurface t;
    t.albedo=mix(mix(sandflat,sandstone,rock),green,fringe);
    t.roughness=mix(.89,.46,wet);
    t.occlusion=grain.b;
    vec3 rippleN=vec3(axis.x,0.,axis.y)*(.24*sin(6.283*wind)*ripples);
    mat3 frame=cotangentFrame(normal,pos,pos.xz);
    t.n=normalize(mix(normal,frame*tangentNormal(grain),.60)+rippleN);
    float city=smoothstep(.09,.68,abs(paved));
    if (city>0.) {
        TerrainSurface slab=pavedSlab(world,uv,frame);
        t.albedo=mix(t.albedo,slab.albedo,city);
        t.roughness=mix(t.roughness,slab.roughness,city);
        t.n=normalize(mix(t.n,slab.n,city));
    }
    t.albedo=mix(t.albedo,vec3(.72,.74,.77),uWeather.x*smoothstep(.52,.98,normal.y));
    return t;
}
