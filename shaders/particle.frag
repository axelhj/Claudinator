#version 460 core
#include "draw.glsl"
                                                                                             
                                                                                           
                                                                    
#include "common.glsl"
#include "noise.glsl"

layout(location = 2) in vec2 vUv;
layout(location = 0) in vec3 vWorldPos;
layout(location = 9) flat in vec4 vInfo;
layout(location = 10) flat in float vRadius;
layout(location = 11) flat in vec3 vSlabU;
layout(location = 12) flat in vec3 vSlabV;
layout(binding = 5) uniform sampler2D uSceneDepth;
layout(location = 0) out vec4 fragColor;

float viewDistance(float depth) {                                        
    float n = uNearFar.x, f = uNearFar.y;
    return n * f / (depth * (f - n) + n);
}

// Render the visible chord of each rolling billow. Age moves noise
// upwards inside an expanding puff without spinning its lighting normal.
vec4 plume() {
    vec2 pixel=fwidth(vUv);
    float footprint=max(pixel.x,pixel.y);
    float r2 = dot(vUv,vUv);
    if (r2>=1.) discard;
    float here = viewDistance(gl_FragCoord.z);
    bool surge=vInfo.x==12. && vInfo.z>1.5;
    float soft = surge ? smoothstep(.058,.54,here/vRadius) : smoothstep(.93,2.1,here/max(vRadius,1.6));
    if (soft<=0.) discard;
    float age=vInfo.y;
    vec2 flow=1.86*vUv + vec2(vInfo.w,-age*3.6);
    if (surge) flow+=vec2(.65*vUv.x+.14*sin(vInfo.w+age*14.),-age*3.8);
    // Resolve only the eddies large enough to avoid horizon shimmer.
    float curl=.5, detail=.5;
    if (footprint<.56) curl=mix(periodicNoise(flow,ivec2(64),37),.5,smoothstep(.22,.56,footprint));
    if (footprint<.21) {
        float fine=periodicNoise(2.84*flow+vec2(curl,age*2.7),ivec2(64),41);
        detail=mix(fine,.5,smoothstep(.073,.21,footprint));
    }
    // Resolve smaller folds on the broad face seen at street level.
    // Shear them by the larger billows, then fade before subpixel scale.
    float fold=0.;
    if (surge && footprint<.055) {
        vec2 drift=vec2(8.7*flow.x,9.*vUv.y-age*14.);
        vec2 eddy=mat2(.8,.6,-.6,.8)*drift+2.7*vec2(detail,curl);
        fold=(periodicNoise(eddy,ivec2(64),197)-.5)*(1.-smoothstep(.016,.055,footprint));
    }
    float field=.71-r2+.91*(curl-.5)+.47*(detail-.5)+.21*fold;
    if (field<=0.) discard;
    float chord=sqrt(field);
    float scene=viewDistance(texelFetch(uSceneDepth,ivec2(gl_FragCoord.xy),0).r);
    // A downward view crosses the shallow vertical extent of the cloud.
    float depthRadius=vRadius;
    if (surge) {
        float height=min(vRadius*.62,mix(clamp(.46*vRadius,4.5,17.4),2.1,smoothstep(.42,1.,age)));
        float vertical=normalize(vWorldPos).y;
        depthRadius=mix(vRadius,height,vertical*vertical);
    }
    float path=clamp((scene-here)/depthRadius+chord,0.,2.*chord);
    float body=smoothstep(.01,.38,field)*(1.-smoothstep(.53,1.,r2));
    float column=surge ? 3.1*(vInfo.z-1.51) : vInfo.z;
    float density=path*body*column*soft*(.82+.36*detail);
    // Dilution in the upper column and a faint silver edge on the sunlit
    // side keep overlapping smoke black at the core with softer edges.
    vec3 n=normalize(uRight*vUv.x+uUp*vUv.y-normalize(vWorldPos)*chord);
    float edge=max(0.,dot(n,kSunDir))*(1.-.84*body)*(1.-.72*uWeather.z);
    vec3 soot=vec3(.016+.035*age+.027*curl+.123*edge)*vec3(1.,.98,.96);
    if (vInfo.x>=12.) {
        // Pale aggregate rolling out from a collapse under the darker smoke.
        float sun=max(dot(n,kSunDir),0.)*(1.-.75*uWeather.z);
        soot=vec3(.39,.335,.268)*(.49+.43*curl+.16*detail+.48*sun+.21*edge);
        if (vInfo.x==13.) {
            // Light gray powder escaping a high floor, diluted by wind.
            soot=mix(soot,vec3(.39,.381,.36)*(.59+.63*sun),.58);
            density*=1.24*(1.-smoothstep(.085,1.,age))*smoothstep(0.,.046,age);
        } else if (vInfo.x==14.) {
            // Light timber and sawdust stay close to the collapsed house.
            soot*=vec3(.86,.64,.41);
            density*=.57*(1.-smoothstep(.12,1.,age))*smoothstep(0.,.052,age);
        } else if (surge) {
            soot*=1.+.28*(detail-.5)+.36*fold+.12*vUv.y;
            density*=(1.24+.32*fold)*(1.-smoothstep(.42,1.,age))*smoothstep(0.,.013,age);
        } else {
            density*=.94*(1.-smoothstep(.16,1.,age))*smoothstep(0.,.033,age);
        }
    }
    float distanceToEye=length(vWorldPos);
    // Match the rain curtain over the terrain. A storm hides the base
    // of a column sooner than the billows that have climbed above it.
    float storm=max(uWeather.y,uWeather.w);
    float veil=storm*(1.-smoothstep(1200.,3300.,uCameraPos.y+vWorldPos.y*.5));
    float haze=1.-exp(-distanceToEye*(.000025+.00016*veil));
    vec3 lit=mix(soot,vec3(.29,.335,.384),haze*(.63+.2*veil));
    float alpha=(1.-exp(-density))*(1.-haze*(.56+.32*veil));
    return vec4(nightLight(lit)*alpha,alpha);
}

// Intersect a ray with a pair of planes in the falling section's frame.
// The last two pairs break the corners off the otherwise rectangular slab.
void slabFaces(vec3 p,vec3 ray,vec3 axis,float extent,inout vec2 interval,inout vec3 normal) {
    float x=dot(p,axis), d=dot(ray,axis);
    if (abs(d)<1.e-6) {
        if (abs(x)>extent) discard;
        return;
    }
    vec2 ends=(-x*sign(d)+vec2(-extent,extent))/abs(d);
    if (ends.x>interval.x) normal=-axis*sign(d);
    interval=vec2(max(interval.x,ends.x),min(interval.y,ends.y));
}

vec4 fallingSlab() {
    mat3 frame=mat3(vSlabU,vSlabV,cross(vSlabU,vSlabV));
    vec3 p=transpose(frame)*(uRight*vUv.x+uUp*vUv.y);
    vec3 ray=transpose(frame)*normalize(vWorldPos);
    float seed=fract(vInfo.z*31.7),pixel=max(fwidth(vUv.x),fwidth(vUv.y));
    vec2 interval=vec2(-3,3);
    vec3 normal=vec3(0);
    slabFaces(p,ray,vec3(1,0,0),.746,interval,normal);
    slabFaces(p,ray,vec3(0,1,0),.41+.155*seed,interval,normal);
    slabFaces(p,ray,vec3(0,0,1),.117,interval,normal);
    slabFaces(p,ray,vec3(.8,.6,0),.69+.14*seed,interval,normal);
    slabFaces(p,ray,vec3(.6,-.8,0),.72-.11*seed,interval,normal);
    if (interval.y<interval.x) discard;
    vec3 hit=p+ray*interval.x;
    vec2 uv=hit.xy+hit.z*vec2(.73,.59)+seed*31.;
    float aggregate=.5;
    if (pixel<.24) aggregate=mix(periodicNoise(uv*7.,ivec2(64),353),.5,smoothstep(.05,.24,pixel));
    if (pixel<.05) aggregate+=(periodicNoise(uv*43.,ivec2(64),73)-.5)*(1.-smoothstep(.01,.05,pixel));
    // Fresh fracture faces are lighter than the smoke-stained outer skin.
    vec3 albedo=mix(vec3(.44,.40,.34),vec3(.21,.185,.16),abs(normal.z));
    vec3 n=frame*normal;
    float diffuse=.57+.19*n.y+1.24*max(0.,dot(kSunDir,n))*(1.-.78*uWeather.z);
    float a=1.-smoothstep(.88,1.,vInfo.y);
    return vec4(nightLight(albedo)*((.62+.77*aggregate)*diffuse*vInfo.z*a),a);
}

void main() {
    if (vInfo.x==11.) {
        fragColor=fallingSlab();
        return;
    }
    if (vInfo.x==5. || vInfo.x>=12.) {
        fragColor=plume();
        return;
    }
    if (vInfo.x==8.) {
        float a=(1.-vInfo.y)*(1.-smoothstep(.2,1.,dot(vUv,vUv)));
        fragColor=vec4(vec3(5.,2.8,.82)*a,a);
        return;
    }
    bool rising = vInfo.x == 1.;
    if ((vInfo.x > 3.5 && vInfo.x < 6.5) || rising) {
        vec2 uv=vUv;
        if (rising) uv.x=uv.x*(1.15+.37*uv.y)+.16*sin(vInfo.w+uv.y*4.-vInfo.y*6.);
        float r2 = dot(uv,uv);
        if (r2 >= 1.0) discard;
        float age = vInfo.y;
        vec2 flow = vUv * 2.25 + vec2(vInfo.w + age, -2.7 * age);
        if (rising) flow.y-=vInfo.y*2.7;
        float curl = periodicNoise(flow,ivec2(64),17);
        float detail = periodicNoise(flow * 2.6 + vec2(curl,age*3.0),ivec2(64),23);
        float field = 0.72 - r2 + .76 * (curl - .5) + .38 * (detail - .5);
        // Integrate the visible chord of the turbulent plume up to scene depth.
        float chord = sqrt(max(0.0,field)) * vRadius;
        float scene = viewDistance(texelFetch(uSceneDepth,ivec2(gl_FragCoord.xy),0).r);
        float here = viewDistance(gl_FragCoord.z);
        float lengthInside = clamp(scene - here + chord,0.0,2.0 * chord);
        float density = lengthInside / vRadius * smoothstep(.05,.4,field)
                      * (1.0-smoothstep(.25,1.0,age)) * smoothstep(.25,.95,here);
        float heat = clamp(vInfo.z + .42 * (detail-.5) - .55*age - .45*r2,0.0,1.0);
        if (rising) heat = clamp(heat+.07-.17*uv.y,0.,1.);
        vec3 fire = mix(vec3(.65,.025,.002),vec3(3.2,.43,.018),smoothstep(.0,.54,heat));
        fire = mix(fire,vec3(6.8,4.6,1.45),smoothstep(.46,1.0,heat));
        if (rising) density*=.78*smoothstep(0.,.1,age);
        float alpha = 1.0 - exp(-.48*density);
        fragColor = vec4(fire*alpha,alpha);
        return;
    }
    if (vInfo.x > 2.5) {

        float seed=fract(vInfo.z*31.7);
        float edge=min(.88-abs(vUv.y+.18*vUv.x),.55-.39*vUv.y-abs(vUv.x+(seed-.5)*.64*vUv.y));
        float pixel=max(.01,fwidth(edge));
        vec3 normal=normalize(cross(dFdx(vWorldPos),dFdy(vWorldPos)));
        if (edge<-.5*pixel) discard;
        // Reuse the tumbling window shard outline for pale chips, wood
        // splinters and tyre fragments. Only glass gets a reflected sky.
        if (vInfo.x>=7.) {
            vec3 tint=vInfo.x==9. ? vec3(.51,.28,.105) :
                      vInfo.x==10. ? vec3(.023,.026,.031) : vec3(.73,.73,.68);
            float a=smoothstep(-.5*pixel,.5*pixel,edge)*(1.-smoothstep(.38,1.,vInfo.y));
            fragColor=vec4(nightLight(tint)*vInfo.z*a,a);
            return;
        }
        vec3 ray=normalize(vWorldPos);
        vec3 reflected=reflect(ray,normal);
        float glint=pow(max(0.,dot(kSunDir,reflected)),54.)*(1.-uWeather.z);
        float rim=1.-smoothstep(.012,.065+pixel,edge);
        float grazing=pow(max(0.,1.-abs(dot(ray,normal))),3.);
        vec3 sky=mix(vec3(.09,.19,.24),vec3(.64,.85,.98),smoothstep(-.14,.36,reflected.y));
        vec3 glass=nightLight(sky*vInfo.z+vec3(rim*.41+glint*3.));
        float a=(.35+.37*rim+.25*grazing+.32*glint)*smoothstep(-.5*pixel,.5*pixel,edge);
        a=min(a,.97)*(1.-smoothstep(.63,1.,vInfo.y))*smoothstep(.16,.62,length(vWorldPos));
        fragColor=vec4(glass*a,a);
        return;
    }
    if (vInfo.x == 2.) {
        float a = .72 * (1.0 - vInfo.y);
        vec3 red = nightLight(vec3(.48, .016, .025) * vInfo.z);
        fragColor = vec4(red * a, a);
        return;
    }
    float r2 = dot(vUv, vUv);
    if (r2 > 1.0) discard;
    float lumps = periodicNoise(vUv * 2.5 + vInfo.w * 3.7, ivec2(64), 11);
    float puff = smoothstep(1.0, 0.25, r2 + 0.35 * (lumps - 0.5));
                                                                 
    float scene = viewDistance(texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r);
    float here = viewDistance(gl_FragCoord.z);
    float soft = clamp((scene - here) / 0.5, 0.0, 1.0) * clamp((here - 0.5) / 2.5, 0.0, 1.0);                     
    float fade = vInfo.y;
    vec3 toEye = normalize(uEye - vWorldPos);
    vec3 n = normalize(uRight * vUv.x + uUp * vUv.y + toEye * sqrt(max(1.0 - r2, 0.0)));
    vec3 albedo = vec3(0.025 + 0.4 * vInfo.z * vInfo.z);                       
    vec3 light = kSunColor * kSunIlluminance / PI * (0.35 + 0.65 * max(dot(n, kSunDir), 0.0)) + skyRadiance(vec3(0, 1, 0));
    float a = puff * soft * smoothstep(0.0, 0.08, fade) * (1.0 - fade) * 0.85;
    fragColor = vec4(nightLight(albedo * light) * a, a);
}
