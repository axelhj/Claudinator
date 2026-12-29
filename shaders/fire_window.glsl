// Match the room and the actual stepped facade. Use render-relative
// coordinates so a pane stays stable several thousand kilometres away.
void facadeLighting(inout vec3 surface,inout vec3 glow) {
    bool lamp=vMaterial==kLampMaterial;
    bool tagged=lamp && vWindowId==0x46495245u;
    if (lamp && !tagged) glow+=vColor*kLampGlow*uDaylight.z;
    if (uFacadeCount.x==0. || uMoving || abs(vNormal.y)>.48) return;
    bool glass=tagged || vMaterial==kGlassMaterial ||
               (vMaterial==kCarGlassMaterial && vWindowId>1u);
    bool backing=vMaterial>=2u && vMaterial<=9u;
    if (!(glass || backing)) return;
    float age=-100., clockAge=0., cover=0.;
    vec2 plane=vec2(0);
    for (int i=0;i<int(uFacadeCount.x);++i) {
        vec4 band=uFacades[4*i+1];
        if (vWorldPos.y<band.x+.02 || vWorldPos.y>band.y-.02) continue;
        vec4 patchCentre=uFacades[4*i];
        vec2 d=vWorldPos.xz-patchCentre.xz;
        if (dot(d,d)>patchCentre.w*patchCentre.w) continue;
        vec4 frame=uFacades[4*i+2];
        vec2 q=vec2(dot(d,vec2(frame.y,-frame.x)),dot(d,frame.xy))+uFacades[4*i+3].xy;
        vec2 edge=abs(q)-frame.zw;
        float inset=max(edge.x,edge.y);
        if (inset>1.0 || inset<-.55) continue;
        // Before the cut mesh arrives, an unloaded storey has no back
        // wall. Shade the old glazing as a dark recess so the sky cannot
        // flash through. Loaded rooms already have real walls behind it.
        if (patchCentre.w<0.) {
            if (inset<=-.30 || vWindowId==0x7FFFE130u) continue;
            bool loaded=uLobbyWindow.zw!=vec2(0.) &&
                float(vWindowId&0xffffffu)==uLobbyWindow.x;
            if (glass && !loaded) {
                float rim=smoothstep(.72,1.,length(d)/abs(patchCentre.w));
                surface=vec3(.012,.009,.007)*(.53+rim);
                glow=vec3(0);
                return;
            }
#ifndef EARLY_DEPTH
            discard;
#endif
            continue;
        }
        float paneAge=band.z-min(48.,max(0.,length(d)-2.5)*2.8);
        if (paneAge<=age || (!glass && (vWindowId>>31)==0u)) continue;
        plane=vec2(edge.x>edge.y ? q.y : q.x,vWorldPos.y-band.x);
        age=paneAge;
        clockAge=band.z;
        cover=1.;
    }
    if (cover==0.) return;
    if (!glass) {
        uint tenant;
        float lit;
        vec3 tint;
        cover=paintedWindow(vWindowId,vUv,tenant,tint,lit);
    }

    // Smoke gives way to deep orange, with gold at the hottest tips.
    // Individual tongues rise behind a slower pulse shared by the room.
    float x=plane.x*2.7;
    // Propagation delays change heat, never the spatial frequency of flicker.
    float t=clockAge*6.2;
    float flicker=.50+.19*sin(t*1.41)+.18*sin(t*2.36+x)+.13*sin(3.21*t+x*1.73);
    float tongue=.46+.20*sin(x+t)+.17*sin(1.7*x-.67*t)+.18*flicker;
    float sill=1.-smoothstep(tongue-.3,tongue+.33,fract(plane.y/3.35));
    float red=smoothstep(.5,21.,age);
    float hot=smoothstep(18.,52.,age);
    float smoke=smoothstep(-15.,-7.,age);
    float weight=cover*smoke;
    vec3 soot=vec3(.18,.185,.19)*(.84+.16*sill);
    // Keep green below the red shoulder of the tone curve even when
    // the whole room flashes. Reserve the yellow core for isolated flames.
    float core=hot*smoothstep(.58,.93,flicker)*smoothstep(.42,.93,sill);
    vec3 heat=mix(vec3(1.33,.175,.006),vec3(1.52,.184,.004),hot);
    heat+=core*vec3(.13,.21,.012);
    float pulse=mix(.48+.51*sill+.18*flicker,(.84+2.7*flicker)*(.51+.96*sill),hot);
    surface=mix(surface,soot*(1.-red),weight);
    glow=mix(glow,heat*(pulse*red),weight);
}
