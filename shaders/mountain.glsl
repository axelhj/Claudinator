// Large exposed beds break up into fluted faces. Two vertical projections
// avoid stretching on cliffs. Retire each octave once it is subpixel.
void mountainSurface(inout TerrainSurface t,vec2 world,float h,vec3 normal,
                     float span,float stand,float patchTone,float rock,float warp) {
    float upland=smoothstep(70.,310.,h);
    float slope=1.-normal.y;
    float face=upland*smoothstep(.04,.31,slope);
    float rubble=upland*smoothstep(.02,.18,slope)*(1.-smoothstep(.26,.55,slope));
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
        // Fractures follow the folded strata, with pale lips on exposed edges.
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
        t.n=normalize(t.n+face*(contour*facet+vec3(0.,.23*(beds-.5),0.)));
        t.albedo=mix(t.albedo,stone,face*.67);
        t.occlusion*=1.-face*(.39*fissure+.15*(1.-exposed));
    }
    // Grass survives on shelves between the rock bands. Patchy talus
    // collects at their feet, with smaller, individually shaded stones close up.
    float grassy=upland*(1.-smoothstep(850.,1320.,h))*(1.-smoothstep(.09,.40,slope));
    float ledge=grassy*smoothstep(.27,.58,.52*stand+.48*patchTone);
    vec3 moss=mix(vec3(.043,.081,.017),vec3(.175,.213,.049),clamp(.53+warp,0.,1.));
    t.albedo=mix(t.albedo,moss,ledge*.77);
    float scree=max(rubble,.55*upland*rock)*smoothstep(.24,.63,.73*stand+.27*(warp+.5));
    if (scree>.01 && span<3.5) {
        vec3 block=reliefNoise(world/2.4+vec2(warp,stand));
        float rocks=smoothstep(.04,.29,block.z);
        vec2 tilt=block.xy;
        if (span<.28) {
            vec3 gravel=reliefNoise(world/.21+block.xy);
            float small=1.-smoothstep(.05,.28,span);
            rocks=max(rocks,small*smoothstep(.07,.24,gravel.z));
            tilt+=small*gravel.xy;
        }
        float strength=scree*(1.-smoothstep(.75,3.5,span));
        t.albedo=mix(t.albedo,mix(vec3(.06,.053,.045),vec3(.34,.32,.28),rocks),strength*.82);
        t.n=normalize(t.n-strength*vec3(tilt.x,0.,tilt.y)*.86);
        t.occlusion*=1.-.26*strength*(1.-rocks);
    }
}
