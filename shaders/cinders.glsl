// Durations are stored in the mesh by gen/cinders.hpp. Embers dwindle
// before the first night has passed. A much slower front strips the ash.
vec3 shadeCinders(vec3 normal,inout vec3 base,inout float roughness,inout float metallic) {
    if ((vMaterial!=19u && vMaterial!=20u) || (vWindowId&0xfffc0000u)!=0x53440000u) return vec3(0.);
    uint kind=(vWindowId>>16u)&3u;
    float age=vPineCover;
    float heatLife=float(vWindowId&255u);
    float ashLife=float((vWindowId>>8u)&255u)*30.;
    bool wood=kind==0u, steel=kind==1u, glass=kind==2u;
    float up=smoothstep(.02,.85,normal.y);
    float rain=max(uWeather.y,.75*uWeather.w);
    vec2 p=vUv;
    float pixel=max(length(dFdx(p)),length(dFdy(p)));
    float sharp=1.-smoothstep(.007,.063,pixel);
    float detail=1.-smoothstep(.055,.32,pixel);

    // Char breaks across the grain. Resolve individual fissures up close,
    // keeping broader deposits when the flecks get smaller than a pixel.
    vec2 q=mat2(.8,.6,-.6,.8)*p;
    float fleck=mix(.5,roadNoise(q*58.,19u),sharp);
    float grit=mix(.5,roadHash(floor(q*194.),29u),1.-smoothstep(.001,.009,pixel));
    vec2 grain=wood ? p*vec2(19.,mix(5.,19.,up)) : q*12.;
    float deposit=mix(.5,roadNoise(p*(wood ? 4.7 : 2.5)+.22*(fleck-.5),39u),detail);
    float flake=mix(.5,roadNoise(grain,28u),sharp);
    float split=abs(flake+.19*(fleck-.5)+.038*(grit-.5)-.49);
    float crack=(1.-smoothstep(.012,.077,split))*sharp;
    float soot=(.39+.51*deposit+.42*fleck+.22*grit)*(1.-(wood ? .72 : .34)*crack);
    base=vColor*soot;
    metallic=steel ? .13+.33*flake : .01;
    roughness=glass ? .49 : steel ? .65+.18*deposit : .94;

    // Ash clings to crevices and settles on the upper faces. Damp ash
    // darkens, leaving more of the oxidised steel and burnt grain visible.
    float life=1.-smoothstep(.43*ashLife,ashLife,age);
    float powder=.58*deposit+.26*flake+.16*fleck+.155*up+.093*(grit-.5);
    float coat=smoothstep(.58,.79,powder-.28*(1.-life));
    float ash=life*coat*(1.-.84*crack)*(.34+.56*up)*(1.-.71*rain)*(glass ? .26 : 1.);
    base=mix(base,vec3(.69,.68,.65)*(.67+.32*fleck+.31*grit),ash);
    metallic*=1.-ash;
    roughness=mix(roughness,.98,ash);

    if (age>=heatLife || glass) return vec3(0.);
    float warmth=1.-smoothstep(.04*heatLife,heatLife,age);
    float bed=smoothstep(.58,.91,deposit+.12*up+.15*(fleck-.5));
    float pulse=.72+.18*sin(2.4*age+deposit*17.)+.1*sin(7.*age+fleck*26.);
    float grains=smoothstep(.31,.77,fleck+.25*(grit-.5));
    float glow=warmth*bed*(.028*detail+crack*(.09+1.53*grains))*pulse;
    glow*=(1.-.88*rain)*(1.-.81*uWeather.x*up);
    return vec3(2.35,.24+.17*fleck,.014)*glow*(steel ? .52 : 1.);
}
