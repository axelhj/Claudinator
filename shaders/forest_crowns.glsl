vec3 crownColour(vec2 uv,vec3 stand,vec3 pos) {
    if (stand.x<.01) {
        // Palm, rubber tree, or emergent hardwood. Reuse one of the
        // already baked side views without a second texture or draw.
        uint model=stand.y<.14 ? 5u : stand.y<.71 ? 13u : 11u;
        uint side=min(15u,uint(stand.z*16.));
        vec4 texel=texture(uImpostorAlbedo,vec3(uv,float(17u*model+side)));
        if (texel.a<.29) discard;
        vec3 ray=pos-uCameraPos;
        float range=length(ray);
        vec3 dir=ray/max(1.,range);
        vec3 tint=mix(vec3(.49,.79,.84),vec3(.86,1.2,.74),.17+.66*stand.z);
        vec3 colour=atlasLight(texel.rgb/texel.a,normalize(vNormal),-dir,range,
                               surfaceCloudShadow(pos),tint,model*2u);
        return nightLight(mix(colour,fogRadiance(dir,range),fogAmount(uCameraPos,pos)));
    }
    float pine = smoothstep(.18,.84,stand.x);
    float v = uv.y;
    float x = 2.*uv.x-1.;
    float detail = 1.-smoothstep(.07,.22,fwidth(v));
    float phase = v*(4.4+3.*stand.z)+stand.y;
    float tier = detail*(.5-abs(2.*fract(phase)-1.));
    float centre = .13*(stand.y-.5)*(1.+v);
    float spread = abs(x-centre);
    float dome = 1.04-4.1*(v-.58)*(v-.58);
    float fir = 1.08*(1.-v)+.23*tier*(1.-v);
    float width = mix(dome,fir,pine);
    width *= smoothstep(.04,.24,v);
    width = max(mix(.079,.045,pine),width);
    if (spread>width) discard;
    float exposure = clamp(.12+.84*v+.16*stand.y-.28*spread+.15*tier,0.,1.);
    vec3 oak = vec3(.115,.185,.034)*uForestTone.rgb;
    if (uForestTone.r>1.6)
        oak *= mix(vec3(1.14,1.47,.84),vec3(.68,.62,.81),smoothstep(.16,.88,stand.z));
    vec3 leaf = mix(oak,vec3(.051,.117,.052)*uPineTone.rgb,pine);
    leaf = mix(leaf,vec3(.53,.57,.60),uWeather.x*(.15+.52*pine)*(.48+.65*exposure));
    float shade = (uDebugOff&32u)==0u ? .28+.61*exposure : .87;
    vec3 sky = skyIrradiance(vec3(0.,1.,0.));
    vec3 sun = kSunColor*kSunIlluminance*(.13+.75*max(kSunDir.y,0.))/PI;
    vec3 colour = shade*leaf*(.61*sky+.85*sun*surfaceCloudShadow(pos));
    vec3 ray = pos-uCameraPos;
    return nightLight(mix(colour,fogRadiance(normalize(ray),length(ray)),fogAmount(uCameraPos,pos)));
}
