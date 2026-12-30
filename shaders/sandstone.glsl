// Tri-planar rock follows exposed faces and shelves. Whole repeats across
// 256 metres keep all three projections stationary after recentering.
void sandstone(inout TerrainSurface t,vec3 p,vec3 n,float amount,float broad,float streak,float span) {
    vec3 w=n*n;
    w*=w;
    w/=max(dot(w,vec3(1)),.0001);
    float layer=float(kRockLayer);
    vec3 q=p;
    q.xz+=mod(uRenderOrigin,256.);
    const mat2 grain=mat2(29.,-13.,13.,29.)/256.;
    vec3 a=vec3(grain*q.zy,layer),b=vec3(grain*q.xz,layer),c=vec3(grain*q.xy,layer);
    float stone=luma(w.x*texture(uAlbedo,a).rgb+w.y*texture(uAlbedo,b).rgb+w.z*texture(uAlbedo,c).rgb);
    float mean=max(luma(textureLod(uAlbedo,vec3(.5,.5,layer),12.).rgb),.01);
    vec4 x=texture(uDetail,a),y=texture(uDetail,b),z=texture(uDetail,c);
    const mat2 unturn=mat2(29.,13.,-13.,29.)/32.;
    vec2 dx=unturn*(x.xy*2.-1.),dy=unturn*(y.xy*2.-1.),dz=unturn*(z.xy*2.-1.);
    vec3 relief=w.x*vec3(0.,dx.y,dx.x)+w.y*vec3(dy.x,0.,dy.y)+w.z*vec3(dz.x,dz.y,0.);
    float cavity=w.x*x.z+w.y*y.z+w.z*z.z;
    // At road scale use a continuous fracture pattern. Sedimentary layers bend
    // around the same faults, softening into larger beds with distance.
    const mat3 turn=mat3(.8,-.6,0., .48,.64,-.6, .36,.48,.8);
    vec3 world=vec3(p.x+uRenderOrigin.x,p.y,p.z+uRenderOrigin.y);
    vec4 plate=rockVolume(turn*(world/19.4));
    float faceSpan=max(span,fwidth(p.y));
    float strength=1.-smoothstep(2.5,13.,faceSpan);
    float fault=plate.w*strength;
    vec3 edge=transpose(turn)*plate.xyz;
    vec4 beds=rockVolume(turn*(world/vec3(71.,36.,45.)));
    float h=p.y+13.*(broad-.5)+3.7*(streak-.5)+7.*fault+21.*beds.w;
    float dh=max(fwidth(h),faceSpan);
    float iron=terrainNoise(vec2(h*.061,2.4*broad+4.),dh*.061);
    float chalk=terrainNoise(vec2(h*.227,1.1*broad+7.8),dh*.227);
    float fine=terrainNoise(vec2(h*.87,streak*.67+12.4),dh*.87);
    float tone=clamp(.24+.27*broad+.23*chalk+.14*fine+.42*fault,0.,1.);
    vec3 ochre=mix(vec3(.29,.122,.056),vec3(.17,.067,.042),iron);
    vec3 pale=mix(vec3(.69,.46,.266),vec3(.55,.28,.175),iron);
    vec3 cliff=mix(ochre,pale,tone);
    float joints=mix(clamp(stone/mean,.39,1.49),1.,smoothstep(.07,.53,faceSpan));
    cliff*=joints*(.81+.16*streak+.1*n.y+.25*beds.w);
    t.albedo=mix(t.albedo,cliff,amount);
    t.n=normalize(mix(t.n,normalize(n+.59*relief*(1.-smoothstep(.08,.51,faceSpan))-.143*strength*edge),amount));
    t.occlusion=mix(t.occlusion,mix(cavity,.95,smoothstep(.15,.55,faceSpan)),amount);
    t.roughness=mix(t.roughness,.81,amount);
}
