#version 460 core
#include "draw.glsl"
                                                                                         
                                                                                       
                                                                         

layout(location = 0) in vec4 aPositionSize;
layout(location = 1) in vec4 aKindFadeShadePhase;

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
                                                                       
    float t = vInfo.w + vInfo.y * 0.8;
    vec2 c = mat2(cos(t), sin(t), -sin(t), cos(t)) * vUv;
    // Buoyant tongues stretch up from the sill. Keep their noise moving
    // inside the plume instead of spinning the entire billboard.
    if (vInfo.x==1.) c=vec2(vUv.x*.95,vUv.y*1.72);
    if (vInfo.x==5. || vInfo.x>=12.) c=vUv; // Keep billow lighting aligned with the sun.
    vWorldPos = a.xyz + (uRight * c.x + uUp * c.y) * (0.5 * a.w);
    if (vInfo.x==8.) {
        vec2 streak=mat2(cos(t),sin(t),-sin(t),cos(t))*vec2(.13*vUv.x,1.35*vUv.y);
        vWorldPos=a.xyz+vRadius*(uRight*streak.x+uUp*streak.y);
    }
    vSlabU=vSlabV=vec3(0);
    if (vInfo.x==11.) {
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
    } else if (vInfo.x>=12.) {
        if (vInfo.z>1.5) {
            // A broad surge is a flattened billow. Keep it level through
            // aircraft rolls, with its round footprint visible from above.
            vec2 up=vec2(uRight.y,uUp.y);
            float tilt=dot(up,up);
            up=tilt>.0001 ? up*inversesqrt(tilt) : vec2(0,1);
            vec2 across=vec2(up.y,-up.x);
            float ceiling=mix(clamp(.46*vRadius,4.5,17.4),2.1,smoothstep(.42,1.,vInfo.y));
            float ratio=min(.62,ceiling/vRadius);
            float height=sqrt(max(0.,1.-tilt*(1.-ratio*ratio)));
            vec2 xy=across*vUv.x+up*vUv.y*height;
            vWorldPos=a.xyz+vRadius*(uRight*xy.x+uUp*xy.y);
        } else {
            float flatten=vInfo.x==13. ? .94 : .68;
            vWorldPos=a.xyz+vRadius*(uRight*vUv.x+uUp*vUv.y*mix(flatten,1.,abs(uUp.y-1.)));
        }
    } else if (vInfo.x==3. || (vInfo.x>=7. && vInfo.x!=8.)) {
        // The pane starts upright in world space. Individual shards
        // tumble about their own axes and settle flat on the pavement.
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
}
