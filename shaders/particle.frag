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

#include "particle_volume.glsl"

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
    vec3 direction=normalize(vWorldPos);
    vec3 ray=transpose(frame)*direction;
    float seed=fract(vInfo.z*31.7),pixel=max(fwidth(vUv.x),fwidth(vUv.y));
    vec2 interval=vec2(-3,3);
    vec3 normal=vec3(0);
    slabFaces(p,ray,vec3(1,0,0),.746,interval,normal);
    slabFaces(p,ray,vec3(0,1,0),.41+.155*seed,interval,normal);
    slabFaces(p,ray,vec3(0,0,1),.117,interval,normal);
    slabFaces(p,ray,vec3(.8,.6,0),.69+.14*seed,interval,normal);
    slabFaces(p,ray,vec3(.6,-.8,0),.72-.11*seed,interval,normal);
    if (interval.y<interval.x) discard;
    vec4 clip=uViewProj*vec4(vWorldPos+direction*(vRadius*interval.x),1.);
    float scene=texelFetch(uSceneDepth,ivec2(gl_FragCoord.xy),0).r;
    if (clip.z>clip.w || clip.z<=scene*clip.w) discard;
    vec3 hit=p+ray*interval.x;
    vec2 uv=hit.xy+hit.z*vec2(.73,.59)+seed*31.;
    float aggregate=.5;
    if (pixel<.24) aggregate=mix(periodicNoise(uv*7.,ivec2(64),353),.5,smoothstep(.05,.24,pixel));
    if (pixel<.05) aggregate+=(periodicNoise(uv*43.,ivec2(64),73)-.5)*(1.-smoothstep(.01,.05,pixel));
    vec3 albedo=mix(vec3(.44,.40,.34),vec3(.21,.185,.16),abs(normal.z));
    vec3 n=frame*normal;
    float diffuse=.57+.19*n.y+1.24*max(0.,dot(kSunDir,n))*(1.-.78*uWeather.z);
    float a=1.-smoothstep(.88,1.,vInfo.y);
    return vec4(nightLight(albedo)*((.62+.77*aggregate)*diffuse*vInfo.z*a),a);
}

void main() {
    if (vInfo.x==17.) {
        float x=abs(vUv.x);
        float edge=1.-smoothstep(.72,1.,x);
        float tread=1.-.24*(1.-smoothstep(.028,.095,abs(x-.41)));
        float grain=periodicNoise((vWorldPos.xz+mod(uCameraPos.xz,16.))*12.,ivec2(192),87);
        float fade=1.-smoothstep(.59,1.,vInfo.y);
        float a=(.65+.26*grain)*edge*tread*fade*vInfo.z;
        a*=1.-smoothstep(45.,85.,length(vWorldPos));
        fragColor=vec4(nightLight(vec3(.004,.004,.006))*a,a);
        return;
    }
    if (vInfo.x==15.) {
        float r2=dot(vUv,vUv);
        float halo=max(0.,1.-r2);
        float hot=exp2(-205.*r2);
        float glare=exp2(-8.*r2)+.18*halo*halo;
        float spike=exp2(-1200.*vUv.y*vUv.y-4.*vUv.x*vUv.x)*halo;
        vec3 glow=vec3(16.,8.,3.)*hot+vec3(3.9,.078,.016)*(glare+.26*spike);
        float power=vInfo.z*smoothstep(.03,.42,length(vWorldPos));
        fragColor=vec4(glow*power,clamp(hot+.15*glare,0.,1.)*power);
        return;
    }
    if (vInfo.x==16.) {
        float r2=dot(vUv,vUv);
        float n=periodicNoise(vUv*2.7+vec2(vInfo.w,vInfo.y),ivec2(64),87);
        float scene=viewDistance(texelFetch(uSceneDepth,ivec2(gl_FragCoord.xy),0).r);
        float soft=smoothstep(0.,vRadius,scene-viewDistance(gl_FragCoord.z)+vRadius*.22);
        float a=.44*soft*vInfo.z*(1.-smoothstep(.0,.79+.21*n,r2+.32*(n-.5)))*
                (1.-smoothstep(.03,1.,vInfo.y));
        vec3 tint=nightLight(vec3(.74,.67,.64)) + vec3(2.4,.066,.013)*exp2(-17.*vInfo.y);
        fragColor=vec4(tint*a,a);
        return;
    }
    if (vInfo.x==11.) {
        fragColor=fallingSlab();
        return;
    }
    if (vVolume.w>0.) {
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
    float a = .72 * (1. - vInfo.y);
    fragColor = vec4(nightLight(vec3(.48, .016, .025) * vInfo.z) * a, a);
}
