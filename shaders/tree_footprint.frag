#version 460 core
#include "draw.glsl"
#include "daylight.glsl"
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
    float height=abs(delta.y)/radius;
    float contact=.29*(1.-smoothstep(0.,1.,length(q)))*(1.-smoothstep(.12,.38,height));
    if (blend==0.) return projected.z*contact;
    // Grow the penumbra towards the projected crown as the mapped shadow
    // recedes. Keep the centre on the ground, including on moderate slopes.
    vec2 centre=projected.xy/radius;
    vec2 edge=q-centre;
    // Strengthening the centre alone saturates at black. Spread the shade
    // over the crown and into its gaps as the last cascade fades instead.
    float farWeight=smoothstep(320.,680.,length(root-uCameraPos));
    float cover=1.-smoothstep(.32+.20*farWeight,1.66+.48*farWeight,length(edge));
    float receive=1.-smoothstep(.28,.92,height);
    // Diffuse light in overcast skies, plus bounce from surrounding snow.
    float soft = (1. - .43*uWeather.z) * (1. - .33*uWeather.x);
    float canopy=.82*soft*blend*cover*receive;
    return projected.z*(contact+(1.-contact)*canopy);
}

void main() {
    float alpha=rootShadow(vWorldPos,vUv,vColor);
    if (alpha<=.001) discard;
    // Keep only the darkest overlapping footprint. Ordinary alpha geometry
    // uses hardware depth and never writes gl_FragDepth.
    gl_FragDepth=alpha*1.e-9;
    oColor=vec4(0.,0.,0.,alpha);
    oIdentity=vTransitionId;
}
