#version 460 core
#include "draw.glsl"
#include "daylight.glsl"
                                                                                         
                                                                                       
                                                                         

layout(location = 0) in vec4 aPositionSize;
layout(location = 1) in vec4 aKindFadeShadePhase;

layout(location = 2) in vec4 aBounds;
layout(location = 3) in float aHeight;
layout(location = 13) flat out vec4 vVolume;
layout(location = 14) flat out vec3 vSmokeLight;
layout(location = 2) out vec2 vUv;
layout(location = 0) out vec3 vWorldPos;
layout(location = 9) flat out vec4 vInfo;
layout(location = 10) flat out float vRadius;
layout(location = 11) flat out vec3 vSlabU;
layout(location = 12) flat out vec3 vSlabV;

void main() {
    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec4 a = aPositionSize;
    vInfo = aKindFadeShadePhase;
    vRadius = .5 * a.w;
    vUv = corners[vertexIndex % 6];
    vVolume=vec4(a.xyz,aHeight);
    vSlabU=vSlabV=vec3(0);
    // Evaluate the local light once per corner, outside the volume march.
    vSmokeLight=vec3(0.);
    bool tyreDust=vInfo.x==12. && vInfo.w<0.;
    if ((vInfo.x==18. || tyreDust) && uDaylight.z>.005) {
        float cutoff=max(9.,uFacadeCount.z);
        for (int i=0;i<int(uFacadeCount.y);++i) {
            vec4 lamp=uFacades[191-i];
            vec3 delta=lamp.xyz-uCameraPos-a.xyz;
            float falloff=dot(delta,delta)/(121.*lamp.w*lamp.w);
            if (falloff>=1.) continue;
            vec3 eye=lamp.xyz-uCameraPos;
            float fade=1.-smoothstep(.59*cutoff,cutoff,dot(eye,eye));
            vec3 tint=abs(lamp.w-.78)<.001 ? vec3(.39,.73,.81) : vec3(1.,.79,.56);
            vSmokeLight+=tint*(fade*(1.-falloff)*(1.-falloff)/(.21+4.4*falloff));
        }
        vSmokeLight*=.45*uDaylight.z;
    }
    if (vInfo.x==17.) {
        vec3 span=aBounds.xyz;
        vec3 across=normalize(vec3(span.z,0.,-span.x));
        across*=sqrt(max(0.,1.-vInfo.w*vInfo.w));
        across.y=vInfo.w;
        vWorldPos=a.xyz+vUv.x*vRadius*across+vUv.y*(.5*span+.018*normalize(span));
        gl_Position=uViewProj*vec4(vWorldPos,1.);
        return;
    }
    if (aHeight>0.) {
        vec2 ndc=mix(aBounds.xy,aBounds.zw,.5*vUv+.5);
        // Depth is clipped to the actual volume interval in the fragment.
        gl_Position=vec4(ndc,1.,1.);
        vWorldPos=(uInvViewProj*vec4(ndc,0.,1.)).xyz;
        return;
    }
                                                                       
    float t = vInfo.w + vInfo.y * 0.8;
    vec2 c = mat2(cos(t), sin(t), -sin(t), cos(t)) * vUv;
    // Buoyant tongues stretch up from the sill. Keep their noise moving
    // inside the plume instead of spinning the entire billboard.
    if (vInfo.x==1.) c=vec2(vUv.x*.95,vUv.y*1.72);
    vWorldPos = a.xyz + (uRight * c.x + uUp * c.y) * (0.5 * a.w);
    if (vInfo.x==8.) {
        vec2 streak=mat2(cos(t),sin(t),-sin(t),cos(t))*vec2(.13*vUv.x,1.35*vUv.y);
        vWorldPos=a.xyz+vRadius*(uRight*streak.x+uUp*streak.y);
    }
    if (vInfo.x==15.) {
        vRadius=clamp(.24+.025*length(a.xyz),.24,2.2*vRadius);
        vWorldPos=a.xyz+vRadius*(uRight*vUv.x+uUp*vUv.y);
    } else if (vInfo.x==11.) {
        // Keep the entire tumbling block inside its camera-facing bound.
        // Its width follows the wall tangent until it peels away.
        float seed=fract(vInfo.z*31.7),age=vInfo.y;
        float turn=age*(1.-.39*age);
        float spin=turn*(seed-.5)*8.;
        float yaw=vInfo.w+turn*(fract(seed*11.8)-.5)*12.;
        float pitch=mix(turn*(4.+12.*seed),1.5708,smoothstep(.72,.91,age));
        vec3 span=vec3(cos(yaw),0,sin(yaw));
        vec3 rise=vec3(-span.z*sin(pitch),cos(pitch),span.x*sin(pitch));
        vSlabU=cos(spin)*span+sin(spin)*rise;
        vSlabV=cos(spin)*rise-sin(spin)*span;
        vWorldPos=a.xyz+vRadius*(uRight*vUv.x+uUp*vUv.y);
    } else if (vInfo.x==3. || (vInfo.x>=7. && vInfo.x<15. && vInfo.x!=8.)) {
        float seed=fract(vInfo.z*31.7), age=vInfo.y;
        float turn=age*(1.-.44*age);
        float spin=seed*6.28 + turn*(seed-.5)*24.;
        float yaw=vInfo.w+turn*(fract(seed*11.8)-.5)*28.;
        float pitch=mix(turn*(9.+seed*21.),1.5708,smoothstep(.57,.84,age));
        vec3 span=vec3(cos(yaw),0,sin(yaw));
        vec3 rise=vec3(-span.z*sin(pitch),cos(pitch),span.x*sin(pitch));
        vec2 shard=mat2(cos(spin),sin(spin),-sin(spin),cos(spin))*vec2(vUv.x*(.52+.58*seed),vUv.y);
        if (vInfo.x==9.) shard*=vec2(.37,1.34);
        vWorldPos=a.xyz+vRadius*(span*shard.x+rise*shard.y);
    }
    gl_Position = uViewProj * vec4(vWorldPos, 1.0);
    if (vInfo.x==11.) {
        // Cull occluded slabs at the front of the bounding sphere. Keep
        // the billboard's screen position for the exact ray intersection.
        vec4 front=uViewProj*vec4(a.xyz+cross(uRight,uUp)*vRadius,1.);
        gl_Position.z=gl_Position.w*front.z/max(uNearFar.x,front.w);
        gl_Position.z=min(gl_Position.z,gl_Position.w);
    }
}
