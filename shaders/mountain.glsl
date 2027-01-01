vec4 rockVolume(ivec3 offset,vec3 p) {
    ivec3 cell = offset + ivec3(floor(p));
    ivec2 c = ivec2(uvec2(cell.xy) + uvec2(317,157)*uint(cell.z));
    vec3 f = fract(p), u = f*f*(3.-2.*f);
    vec4 lo = vec4(terrainHash(c), terrainHash(c+ivec2(1,0)),
                   terrainHash(c+ivec2(0,1)), terrainHash(c+1));
    c += ivec2(317,157);
    vec4 hi = vec4(terrainHash(c), terrainHash(c+ivec2(1,0)),
                   terrainHash(c+ivec2(0,1)), terrainHash(c+1));
    vec4 v = mix(lo,hi,u.z);
    vec2 h = mix(v.xz,v.yw,u.x);
    vec4 dz = hi-lo;
    vec3 d = vec3(mix(v.y-v.x,v.w-v.z,u.y), h.y-h.x,
                  mix(mix(dz.x,dz.y,u.x),mix(dz.z,dz.w,u.x),u.y));
    return vec4(6.*f*(1.-f)*d,mix(h.x,h.y,u.y)-.5);
}

float rockCorner(ivec3 cell) {
    return terrainHash(ivec2(uvec2(cell.xy) + uvec2(317,157)*uint(cell.z)));
}
vec4 rockPlanes(ivec3 offset,vec3 p) {
    ivec3 cell = offset + ivec3(floor(p));
    vec3 f = fract(p);
    vec3 first = f.x>=f.y && f.x>=f.z ? vec3(1,0,0) : f.y>=f.z ? vec3(0,1,0) : vec3(0,0,1);
    vec3 last = f.z<=f.y && f.z<=f.x ? vec3(0,0,1) : f.y<=f.x ? vec3(0,1,0) : vec3(1,0,0);
    float a = rockCorner(cell), b = rockCorner(cell+ivec3(first));
    float c = rockCorner(cell+1-ivec3(last)), d = rockCorner(cell+1);
    vec3 g = first*(b-a) + (1.-first-last)*(c-b) + last*(d-c);
    return vec4(g, a+dot(f,g)-.5);
}

vec4 rockVolume(vec3 p) { return rockVolume(ivec3(0),p); }
vec4 rockPlanes(vec3 p) { return rockPlanes(ivec3(0),p); }

vec4 stoneNoise(vec3 p, mat3 turn, float size, bool planes) {
    mat2x3 axes=mat2x3(round(turn[0]*(256./size)),round(turn[2]*(256./size)));
    ivec2 cell=ivec2(round(uRenderOrigin/256.));
    ivec3 offset=cell.x*ivec3(axes[0])+cell.y*ivec3(axes[1]);
    vec3 local=axes*(p.xz/256.)+turn[1]*(p.y/size);
    return planes ? rockPlanes(offset,local) : rockVolume(offset,local);
}

void nearStone(inout TerrainSurface t, vec3 point, vec3 normal, float span,
               float amount, float rubble, uint style, float range) {
    const mat3 turn = mat3(.8,-.6,0., .48,.64,-.6, .36,.48,.8);
    // Slot zero is the live material. Keep the H1 reference variants
    // independent so each camera can still be compared against them.
    bool live = style==0u;
    bool broken = style==5u;
    float close = live ? 1.-smoothstep(42.,105.,range) : 0.;
    float layers = live ? smoothstep(46.,109.,range)*(1.-.75*smoothstep(145.,380.,range)) : float(style==2u);
    vec4 body = stoneNoise(point,turn,broken ? 4.7 : 3.7,broken);
    vec4 chips = stoneNoise(point,turn*turn,broken || live ? 1.26 : .91,broken || live);
    float crisp = 1.-smoothstep(.16,.76,span);
    float fine = 1.-smoothstep(.028,.16,span);
    if (live) crisp *= 1.-.48*smoothstep(110.,360.,range);
    float seam = body.w + .29*crisp*chips.w;
    float cut = 1.-smoothstep(.009,.064+.13*span,abs(seam));
    vec3 slope = transpose(turn)*(body.xyz + crisp*.68*transpose(turn)*chips.xyz);
    float grain = 0.;
    if (fine>0.) {
        vec4 grit = broken || live ? stoneNoise(point,transpose(turn),.28,true) : stoneNoise(point,mat3(1.),.19,false);
        if (broken || live) grit.xyz = turn*grit.xyz;
        grain = grit.w*fine;
        slope += (.43+.46*rubble)*fine*grit.xyz;
    }
    float dust = 1.-smoothstep(.009,.058,span);
    if (dust>0.) {
        vec4 grit = stoneNoise(point,turn,.068,true);
        slope += dust*.65*transpose(turn)*grit.xyz;
        grain += dust*grit.w;
    }
    float vein = 0.;
    if (layers>0.) {
        vec3 axis = normalize(vec3(.32,1.,-.16));
        float depth = dot(point.xz/256.,round(axis.xz*(.32*256.)))+point.y*axis.y*.32
                    + .65*body.w + .16*chips.w;
        float bed = abs(fract(depth)-.5);
        vein = (1.-smoothstep(.012,.14,bed))*layers*crisp*smoothstep(-.4,.15,body.w+.2*chips.w);
        slope += axis * sign(fract(depth)-.5)*vein;
    }
    float joint = cut * (1.-smoothstep(.38,1.8,span));
    if (live) joint *= 1.-.64*smoothstep(52.,158.,range);
    float tone = .94 + .42*body.w + .46*crisp*chips.w + .52*grain - .19*joint - .34*vein;
    tone *= mix(1.,.92 + .42*body.w + .38*chips.w*crisp,broken ? 1. : .78*close);
    tone = max(.14,tone);
    vec3 stone = t.albedo * mix(vec3(.96,.985,1.015),vec3(1.13,1.,.86),live ? .70*layers : layers);
    t.albedo = mix(t.albedo,stone*tone,amount);
    t.occlusion *= 1.-amount*(.17*joint+.12*vein);
    vec3 tangent = slope - normal*dot(normal,slope);
    float rough = style==3u ? .64 : broken ? .56 : .29+.29*close;
    t.n = normalize(t.n - tangent * amount * (rough+.15*joint)*(.55+.45*crisp));
}

void ridgeErosion(inout TerrainSurface t,vec3 p,vec3 n,float span,float weight) {
    const mat3 turn=mat3(.8,0.,.6, 0.,1.,0., -.6,0.,.8);
    vec3 q=turn*p;
    vec4 wall=rockVolume(q/vec3(367.,284.,475.));
    float bed=q.y+.143*q.x-.096*q.z+51.*wall.w;
    vec4 stepField=rockVolume(vec3(q.x/272.,bed/67.,q.z/230.));
    vec3 g=vec3(q.x+.162*q.y,q.y,q.z-.083*q.y);
    float medium=1.-smoothstep(14.,55.,span);
    vec4 slot=vec4(0.);
    if (medium>.001) slot=medium*rockPlanes(g/vec3(57.,286.,71.)+vec3(wall.w,0.,.83*wall.w));
    float fine=1.-smoothstep(3.,21.,span);
    vec4 rib=vec4(0.);
    if (fine>.001) rib=rockPlanes(g/vec3(19.,76.,16.)+vec3(slot.w,.28*stepField.w,wall.w));
    float joint=slot.w+.19*wall.w+.26*fine*rib.w;
    float shadow=medium*(1.-smoothstep(.012,.097+.006*span,abs(joint)));
    float terrace=smoothstep(-.19,.13,stepField.w+.27*wall.w);
    float strata=1.-smoothstep(.014,.055+.007*span,abs(stepField.w+.093));
    vec3 mineral=mix(vec3(.84,.9,1.08),vec3(1.24,1.09,.92),smoothstep(-.25,.25,wall.w));
    float colour=(.93+.47*terrace+.19*strata+.53*fine*rib.w)*(1.-.48*shadow);
    t.albedo*=mix(vec3(1.),mineral*colour,weight);
    t.occlusion*=1.-weight*(.27*shadow+.081*(1.-terrace));
    vec3 slope=slot.xyz*vec3(1.,.2,.8)+fine*rib.xyz*vec3(.62,.15,.65);
    vec3 across=stepField.xyz*vec3(.246,1.,.29);
    vec3 gradient=transpose(turn)*(.69*sign(joint)*slope+.21*across+.13*wall.xyz);
    t.n=normalize(t.n-weight*(gradient-n*dot(n,gradient)));
}

// Large exposed beds break up into fluted faces. Two vertical projections
// avoid stretching on cliffs. Retire each octave once it is subpixel.
void mountainSurface(inout TerrainSurface t,vec2 local,float h,vec3 normal,
                     float span,float stand,float patchTone,float rock,float warp,float distanceToEye,
                     float paving,float grain) {
    float slope=1.-normal.y;
    // Keep the large patterns traced by the slope. A hard 0.98 cutoff
    // exposed the interpolated normals as a bright outline at every LOD.
    float incline=smoothstep(.005,.037+.019*warp,slope);
    float edge=max(incline,smoothstep(.05,.37,rock))*(1.-smoothstep(0.,.32,abs(paving)));
    if (edge<=0.) return;
    vec2 world=local+uRenderOrigin;
    float upland=smoothstep(70.,310.,h)*edge;
    float face=upland*smoothstep(.04,.31,slope);
    float rubble=upland*smoothstep(.02,.18,slope)*(1.-smoothstep(.26,.55,slope));
    uint style = (uDebugOff >> 8u) & 15u;
    float nearWeight = style==1u ? 0. : 1.-smoothstep(680.,1450.,distanceToEye);
    float broad = style==0u ? .53*smoothstep(60.,245.,distanceToEye)*nearWeight : 0.;
    if (face>0.) {
        vec2 axis=normal.xz*normal.xz;
        float weight=axis.x/max(.001,axis.x+axis.y);
        vec2 drift=vec2(23.*(stand-.5)+.19*h, h+31.*(patchTone-.5));
        vec2 a=(vec2(world.y,0.)+drift)/vec2(42.,155.);
        vec2 b=(vec2(world.x,0.)+drift)/vec2(42.,155.);
        float folds=mix(terrainNoise(b,span/54.),terrainNoise(a,span/54.),weight);
        float fine=1.-smoothstep(3.,16.,span);
        vec2 offset=vec2(.73*folds+.31*warp,.64*stand);
        float split=mix(terrainNoise(4.*b+offset,span/13.),terrainNoise(4.*a+offset,span/13.),weight);
        float beds=terrainNoise(vec2(.033*h+1.85*stand+.32*folds+.006*world.x-.01*world.y,
                                     world.y*.014+world.x*.007+2.*patchTone),span/22.);
        float joint=.58*split+.29*folds+.13*beds+.19*warp;
        float fissure=(1.-smoothstep(.11,.35,joint))*fine;
        float lip=smoothstep(.56,.86,joint)*fine;
        float weather=smoothstep(.22,.80,.47*patchTone+.31*stand+.22*beds);
        vec3 stone=mix(vec3(.085,.096,.119),vec3(.39,.349,.294),weather);
        float exposed=smoothstep(.20,.80,.54*folds+.46*beds);
        stone*=(.63+.52*exposed+.28*lip+.42*(split-.5))*(1.-.48*fissure);
        vec3 contour=normalize(vec3(-normal.z,0.,normal.x));
        float facet=.48*(folds-.5)+.64*(split-.5)*fine-.17*fissure;
        if (broad>0.) {
            float ledge = smoothstep(.34,.61,beds+.24*(folds-.5));
            float cleft = 1.-smoothstep(.20,.44,.72*split+.28*folds);
            vec3 run = vec3(world.x+.18*h, h+6.*folds, world.y-.26*h);
            vec4 bedding = rockPlanes(run/vec3(13.,29.,17.));
            float brokenBed = bedding.w + .18*(beds-.5) + .09*warp;
            float stepEdge = smoothstep(.018,.19+.035*span,abs(brokenBed));
            stone *= mix(1.,(.72+.56*ledge)*(1.-.54*cleft)*(.55+.55*stepEdge+.33*bedding.w),broad);
            vec3 shear = vec3(bedding.x,.45*bedding.y,bedding.z)*sign(brokenBed);
            t.n -= broad*face*(.45-.18*stepEdge)*(shear-normal*dot(shear,normal));
            facet += broad*(.94*(split-.5)-.28*cleft);
            t.n += vec3(0.,broad*face*.40*(ledge-.5),0.);
        }
        t.n=normalize(t.n+face*(contour*facet+vec3(0.,.23*(beds-.5),0.)));
        t.albedo=mix(t.albedo,stone,face*(.67+.22*broad));
        t.occlusion*=1.-face*(.39*fissure+.15*(1.-exposed));
    }
    float ridge=face*smoothstep(365.,1250.,distanceToEye)*(1.-smoothstep(42.,135.,span));
    if (style==0u && ridge>.002) ridgeErosion(t,vec3(world.x,h,world.y),normal,span,ridge);
    float grassy=upland*(1.-smoothstep(850.,1320.,h))*(1.-smoothstep(.09,.40,slope));
    float ledge=grassy*smoothstep(.27,.58,.52*stand+.48*patchTone);
    vec3 moss=mix(vec3(.043,.081,.017),vec3(.175,.213,.049),clamp(.53+warp,0.,1.));
    if (style==0u) {
        float shelf=smoothstep(260.,580.,h)*(1.-smoothstep(960.,1280.,h));
        float blades=(clamp(grain,.62,1.42)-1.)*(1.-smoothstep(.055,.38,span));
        float soil=1.-smoothstep(.105,.295,slope+.08*(stand-.5)+.05*warp-.032*blades);
        float turf=smoothstep(.22,.55,.55*patchTone+.45*stand);
        ledge=mix(ledge,soil*edge*(.62+.58*turf),shelf);
        moss=mix(moss,mix(vec3(.075,.119,.021),vec3(.257,.294,.065),turf),shelf);
        // Keep individual blades visible through the yellow-green turf.
        moss*=1.+.72*blades;
    }
    t.albedo=mix(t.albedo,moss,ledge*.77);
    float scree=max(rubble,.55*upland*rock)*smoothstep(.24,.63,.73*stand+.27*(warp+.5));
    if (scree>.01 && span<3.5 && nearWeight<1.) {
        vec3 block=reliefNoise(groundGrid(local,ivec2(5,0),12),vec2(warp,stand));
        float rocks=smoothstep(.04,.29,block.z);
        vec2 tilt=block.xy;
        if (span<.28) {
            vec3 gravel=reliefNoise(groundGrid(local,ivec2(100,0),21),block.xy);
            float small=1.-smoothstep(.05,.28,span);
            rocks=max(rocks,small*smoothstep(.07,.24,gravel.z));
            tilt+=small*gravel.xy;
        }
        float strength=scree*(1.-smoothstep(.75,3.5,span))*(1.-nearWeight);
        t.albedo=mix(t.albedo,mix(vec3(.06,.053,.045),vec3(.34,.32,.28),rocks),strength*.82);
        t.n=normalize(t.n-strength*vec3(tilt.x,0.,tilt.y)*.86);
        t.occlusion*=1.-.26*strength*(1.-rocks);
    }
    float amount = nearWeight * max(face, max(scree, .72*upland*rock)) * (1.-smoothstep(.65,2.4,span));
    if (style==0u) amount *= 1.-.22*smoothstep(130.,330.,distanceToEye);
    if (amount>.001) nearStone(t,vec3(local.x,h,local.y),normal,span,amount,rubble,style,distanceToEye);
}

// Wind strips the upwind faces and deposits snow below the lee ridges.
// Rock can remain visible above the permanent ice line. Patches of blue
// ice collect in sheltered, gently inclined channels below the divide.
void alpineCover(inout TerrainSurface t,vec3 pos,vec3 normal,float span,float grain) {
    if (pos.y<=900.) return;
    float lee=.5-.5*dot(normal.xz,vec2(.55,-.83));
    float rolls=groundNoise(pos.xz,ivec2(3,-4),1200,vec2(0),span/240.);
    float wind=groundNoise(pos.xz,ivec2(-24,7),16250,vec2(20.,6.),span/650.);
    float basin=groundNoise(pos.xz,ivec2(7,3),4270,vec2(0),span/850.);
    float line=1640.+580.*(wind-lee)+250.*(rolls-.5)+310.*(basin-.5);
    float cover=smoothstep(line-180.,line+180.,pos.y)*smoothstep(900.,1170.,pos.y);
    float slope=1.-normal.y;
    float ledge=.27*(t.n.y-normal.y)*(1.-smoothstep(18.,68.,span));
    float hold=.013+.095*lee+.048*rolls+.032*(grain-wind);
    float retain=1.-smoothstep(hold,hold+.155,slope-ledge);
    float frost=smoothstep(1810.,2360.,pos.y);
    float snow=cover*mix(retain,.07+.93*retain,frost);
    float glacier=smoothstep(.47,.78,.70*basin+.30*rolls)*smoothstep(.32,.68,lee);
    glacier*=1.-smoothstep(.044,.17,slope);
    vec3 rock=t.albedo*vec3(.69,.75,.86)*(.80+.34*basin);
    vec3 powder=vec3(.72,.79,.84)*(.88+.21*grain);
    vec3 ice=vec3(.25,.43,.52)*(.88+.22*rolls);
    t.albedo=mix(mix(t.albedo,rock,frost),mix(powder,ice,glacier),snow);
    t.roughness=mix(t.roughness,mix(.8,.32,glacier),snow);
    t.n=normalize(mix(t.n,normal,snow*.62));
}
