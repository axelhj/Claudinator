#version 460 core
#include "draw.glsl"
#include "daylight.glsl"
#include "noise.glsl"
#include "woodland_shade.glsl"
layout(location = 0) in vec3 vWorldPos;
layout(location = 2) in vec2 vUv;
layout(location = 3) in vec3 vColor;
layout(location = 8) flat in uint vTransitionId;
layout(binding = 11) uniform sampler2D uOccupiedDepth;
layout(location = 0) out vec4 oColor;
layout(location = 1) out uint oIdentity;
float rootShadow(vec3 root,vec2 size,vec3 projected) {
    float depth = texelFetch(uOccupiedDepth,ivec2(gl_FragCoord.xy),0).r;
    if (depth <= 0. || gl_FragCoord.z < depth) discard;
    vec2 ndc = gl_FragCoord.xy * 2. / vec2(uSceneSize) - 1.;
    vec4 p = uInvViewProj * vec4(ndc,depth,1.);
    vec3 delta = p.xyz / p.w - root;
    float radius=size.x, blend=size.y;
    vec2 q=delta.xz/radius;
    if (blend<0.) {
        vec3 n=cross(dFdx(delta),dFdy(delta));
        float offset=delta.y-dot(projected.xy,delta.xz);
        float distanceFromGround=abs(offset);
        // Keep the soot continuous down the bowl of a dropped bomb. Leave
        // the tighter rejection above grade on roofs and overpasses.
        float bowl=step(19.9,radius)*(1.-smoothstep(.0,.30,length(q)));
        float tolerance=.45+.16*length(delta.xz)+(offset<0. ? 2.2*bowl : 0.);
        float receive=(1.-smoothstep(.48*tolerance,tolerance,distanceFromGround))
            *smoothstep(.25,.65,abs(n.y)/max(1.e-10,length(n)));
        float r=length(q);
        if (r>=1. || receive<=0.) discard;
        vec2 st = delta.xz + mod(root.xz+uRenderOrigin,256.);
        float rough=periodicNoise(st*.5,ivec2(128),17)-.5;
        float grain=periodicNoise(st*4.,ivec2(1024),23)-.5;
        float edge=1.-smoothstep(.29,.91,r+.32*rough+.15*grain);
        return projected.z*receive*edge*(.92+.10*grain-.27*bowl);
    }
    float height=abs(delta.y)/radius;
    float contact=.29*(1.-smoothstep(0.,1.,length(q)))*(1.-smoothstep(.12,.38,height));
    if (blend==0.) return projected.z*contact;
    vec2 centre=projected.xy/radius;
    vec2 edge=q-centre;
    // At altitude the disc of the crown and the ground are both
    // visible. Taper the penumbra towards the trunk and retain sky fill
    // instead of stamping a dark circle beside every tree.
    float farWeight=smoothstep(320.,680.,length(root-uCameraPos));
    float aerial=smoothstep(85.,270.,uCameraPos.y-root.y);
    float along=clamp(-dot(edge,centre)/max(.001,dot(centre,centre)),0.,.42);
    vec2 spread=edge+centre*along;
    float cover=1.-smoothstep(.32+.20*farWeight,1.66+.48*farWeight,
                              mix(length(edge),length(spread)*1.13,aerial));
    float receive=1.-smoothstep(.28,.92,height);
    float soft = (1. - .43*uWeather.z) * (1. - .33*uWeather.x);
    float canopy=mix(.82,.43,aerial)*soft*blend*cover*receive;
    if ((uDebugOff&32769u)==0u) {
        float limit=uShadowFar[kCascades-1];
        vec3 ray=p.xyz/p.w-uCameraPos;
        float shade=woodlandShade(limit,dot(ray,uCameraForward),length(ray),length(q),height);
        canopy+=soft*(1.-canopy)*shade*(1.-.52*aerial);
    }
    return projected.z*(contact+(1.-contact)*canopy);
}

void main() {
    float alpha=rootShadow(vWorldPos,vUv,vColor);
    if (alpha<=.001) discard;
    gl_FragDepth=alpha*1.e-9;
    oColor=vec4(0.,0.,0.,alpha);
    oIdentity=vTransitionId;
}
