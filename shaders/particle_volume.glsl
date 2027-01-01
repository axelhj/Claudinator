layout(location = 13) flat in vec4 vVolume;
layout(location = 14) flat in vec3 vSmokeLight;
layout(binding = 8) uniform sampler2D uBillows;

vec4 plume() {
    float pixel=max(fwidth(vUv.x),fwidth(vUv.y));
    vec3 ray=normalize(vWorldPos);
    vec3 radii=vec3(vRadius,vVolume.w,vRadius);
    vec3 local=ray/radii;
    float scale=length(local);
    local/=scale;
    vec3 centre=vVolume.xyz/radii;
    float mid=dot(centre,local);
    vec3 closest=local*mid-centre;
    float discriminant=1.-dot(closest,closest);
    if (discriminant<=0.) discard;
    float halfChord=sqrt(discriminant);
    float forward=dot(ray,cross(uUp,uRight));
    float scene=viewDistance(texelFetch(uSceneDepth,ivec2(gl_FragCoord.xy),0).r);
    float first=max(-halfChord,uNearFar.x*scale/forward-mid);
    float last=min(halfChord,scene*scale/forward-mid);
    if (last<=first) discard;

    float age=vInfo.y;
    bool smoke=vInfo.x==0., tyre=vInfo.x==18., surge=vInfo.x==12. && vInfo.z>1.5;
    bool tyreDust=vInfo.x==12. && vInfo.w<0.;
    float opacity=vInfo.z*(tyreDust ? .18 : 1.);
    if (tyre) opacity*=.39*smoothstep(0.,.025,age)*(1.-smoothstep(.09,1.,age));
    else if (smoke) opacity=.88*smoothstep(0.,.08,age)*(1.-age);
    else if (surge) opacity=3.84*(opacity-1.51)*(1.-smoothstep(.42,1.,age))*smoothstep(0.,.013,age);
    else if (vInfo.x==12.) opacity*=.94*(1.-smoothstep(.16,1.,age))*smoothstep(0.,.033,age);
    else if (vInfo.x==13.) opacity*=1.24*(1.-smoothstep(.085,1.,age))*smoothstep(0.,.046,age);
    else if (vInfo.x==14.) opacity*=.57*(1.-smoothstep(.12,1.,age))*smoothstep(0.,.052,age);
    if (opacity<=.001) discard;

    // March only the visible chord. Sample two skew planes of the baked
    // cloud field in local space so the rolling detail survives camera turns.
    // A clipped chord can be much shorter than the diameter. Hold sample
    // spacing steady and fade in the last partial interval as it appears.
    float intervals=pixel>.18 ? 2. : pixel>.045 ? 4. : clamp((last-first)*5.,3.,8.);
    int steps=int(ceil(intervals));
    float dt=(last-first)/intervals;
    float mip=clamp(log2(max(pixel*145.,1.)),0.,7.);
    // Keep temperature independent from opacity and the noise phase.
    float heat=tyre ? floor(vInfo.w*.125)/255. : 0.;
    float phase=tyre ? mod(vInfo.w,8.) : vInfo.w;
    vec3 drift=vec3(phase*.19,-age*(surge ? 1.6 : .81),phase*.37);
    vec3 sun=normalize(kSunDir/radii);
    float light=0.,transmission=1.,soot=0.;
    float fresh=smoothstep(.04,.64,heat)*(1.-smoothstep(.12,.67,age));
    for (int i=0;i<steps && transmission>.03;++i) {
        float span=min(1.,intervals-float(i));
        vec3 p=closest+local*(first+(float(i)+.5*span)*dt);
        vec3 q=p+drift;
        float curl=textureLod(uBillows,.35*(q.xy+vec2(.55,-.67)*q.z),mip).a-.5;
        float detail=0.;
        if (steps>2) detail=textureLod(uBillows,.83*(q.zy+vec2(-.82,.33)*q.x)+.14*curl,mip+1.).a-.5;
        float shell=1.-dot(p,p);
        float density=tyre ? smoothstep(.0,.92,shell+.32*curl+.12*detail)*smoothstep(0.,.22,shell)
                           : smoothstep(.04,.55,shell-.26+.92*curl+.52*detail)*smoothstep(0.,.23,shell);
        // Shade the low, dense part of the wake by height. A radial colour
        // ramp would outline every overlapping puff along the tyre track.
        float core=tyre ? fresh*(1.-smoothstep(.10,.71,abs(p.y+.06+.48*curl+.17*detail))) : 0.;
        float a=1.-exp(-density*(1.+2.45*core)*opacity*dt*span);
        soot+=transmission*a*core;
        float lit=clamp(.42+.64*dot(p,sun)+.53*curl+.23*detail,0.,1.);
        light+=transmission*a*lit;
        transmission*=1.-a;
    }
    float alpha=1.-transmission;
    if (alpha<.001) discard;
    light=light/alpha*(1.-.72*uWeather.z);
    vec3 colour;
    if (tyre) {
        float black=smoothstep(.09,.87,soot/alpha);
        colour=mix(vec3(.31,.33,.36),vec3(.008,.010,.013),black)*(.65+.74*light);
    }
    else if (smoke) colour=vec3(.025+.4*vInfo.z*vInfo.z)*(.53+1.48*light);
    else if (vInfo.x==5.) colour=vec3(1.,.98,.96)*(.013+.032*age+.094*light*light);
    else {
        colour=(vInfo.x==13. ? vec3(.39,.381,.36) : vec3(.39,.335,.268))*(.49+.83*light);
        if (vInfo.x==14.) colour*=vec3(.86,.64,.41);
        if (tyreDust) colour*=vec3(1.25,.78,.42);
    }
    float storm=max(uWeather.y,uWeather.w);
    float veil=storm*(1.-smoothstep(1200.,3300.,uCameraPos.y+vVolume.y*.5));
    float haze=1.-exp(-length(vVolume.xyz)*(.000025+.00016*veil));
    colour=mix(colour,vec3(.29,.335,.384),haze*(.63+.2*veil));
    alpha*=1.-haze*(.56+.32*veil);
    return vec4((nightLight(colour)+colour*vSmokeLight)*alpha,alpha);
}
