// Anchor procedural ripples in the infinite world, retaining centimetres
// even when the scene origin is millions of metres from the first city.
// Integer lattice translation keeps the field continuous over a rebase.
// Return the height and analytic slope of cubic value noise.
vec3 inlandSwell(vec2 local, ivec2 origin, ivec2 num, int den) {
    ivec2 whole = origin*num;
    ivec2 base = whole/den;
    vec2 p = (vec2(whole-base*den) + local*vec2(num))/float(den);
    ivec2 cell = base + ivec2(floor(p));
    vec2 f = fract(p);
    vec2 ds = 6.*f*(1.-f);
    vec2 s = f*f*(3.-2.*f);
    float a = terrainHash(cell);
    float b = terrainHash(cell+ivec2(1,0));
    float c = terrainHash(cell+ivec2(0,1));
    float d = terrainHash(cell+ivec2(1,1));
    float left = mix(a,c,s.y);
    float right = mix(b,d,s.y);
    return vec3(mix(left,right,s.x),ds*vec2(right-left,mix(c-a,d-b,s.x)));
}

struct FreshWave {
    vec2 slope;
    float height;
    float wind;
    float gust;
};

FreshWave inlandWaves(vec2 p,ivec2 grid,vec2 flow,float t,float fp) {
    // Uneven wind lanes with short, cross-cutting wavelets. The current
    // advects the fine detail without rotating the wind over river joints.
    vec3 lanes = inlandSwell(p-.81*t*vec2(.55,.21),grid,ivec2(2,5),79);
    vec3 longWave = inlandSwell(p+t*vec2(-.18,.32),grid,ivec2(3,5),19);
    vec2 q = p-t*flow + 1.12*lanes.yz + .54*longWave.yz;
    float gust = smoothstep(.16,.88,.72*lanes.x+.28*longWave.x);
    vec3 swarm = inlandSwell(q+vec2(.13,-.41)*t,grid,ivec2(2,5),3);
    vec2 slope = .05*longWave.yz*(1.-smoothstep(.65,3.,fp));
    slope += .092*swarm.yz*vec2(.64,1.)*(1.-smoothstep(.14,.66,fp));
    float crest = swarm.x;
    if (fp<.4) {
        vec3 crossWave = inlandSwell(q-vec2(.32,.08)*t+swarm.yz*.087,grid,ivec2(7,3),2);
        float fine = 1.-smoothstep(.048,.4,fp);
        slope += .079*crossWave.yz*vec2(1.,.61)*fine;
        float capillary = 1.-smoothstep(.012,.087,fp);
        if (capillary>.0) {
            vec3 fineWave = inlandSwell(q+vec2(.055,-.24)*t,grid,ivec2(4,11),1);
            slope += .049*capillary*fineWave.yz;
            crest += .43*(fineWave.x-.5)*capillary;
        }
        crest += .48*(crossWave.x-.5)*fine;
    }
    slope *= .48 + .99*gust + .65*uWeather.y;
    return FreshWave(slope,crest,lanes.x,gust);
}

// Small, bounded flashes of the key light. Broaden the lobe as the
// footprint grows to avoid bright single-pixel sparks in distant water.
vec3 waterGlints(vec3 normal,vec3 view,float fp,float visibility) {
    float sun = max(dot(normal,kSunDir),0.);
    vec3 sum = view+kSunDir;
    vec3 h = sum*inversesqrt(max(.0001,dot(sum,sum)));
    float a = .031+.056*smoothstep(.002,.25,fp)+.04*uWeather.y;
    float ndv = max(0.,dot(normal,view));
    vec3 sky = fresnelSchlick(clamp(dot(view,h),0.,1.),vec3(.023));
    float shine = distributionGGX(clamp(dot(normal,h),0.,1.),a)*visibilitySmith(sun,max(.025,ndv),a);
    vec3 reflected = sky * kSunColor * kSunIlluminance * (sun*visibility*shine);
    return (3.4*reflected/(3.4+reflected))*smoothstep(.012,.18,ndv);
}
