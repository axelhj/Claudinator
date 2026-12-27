#ifdef PBR_ALPHA_TARGET
float rootShadow(vec3 root,vec2 size,vec3 projected) {
    float depth = texelFetch(uOccupiedDepth,ivec2(gl_FragCoord.xy),0).r;
    if (depth <= 0. || gl_FragCoord.z < depth) discard;
    vec2 ndc = gl_FragCoord.xy * 2. / vec2(textureSize(uOccupiedDepth,0)) - 1.;
    vec4 p = uInvViewProj * vec4(ndc,depth,1.);
    vec3 delta = p.xyz / p.w - root;
    float radius=size.x, blend=size.y;
    vec2 q=delta.xz/radius;
    float height=abs(delta.y)/radius;
    float contact=.29*(1.-smoothstep(0.,1.,length(q)))*(1.-smoothstep(.12,.38,height));
    // Grow the penumbra towards the projected crown as the mapped shadow
    // recedes. Keep the centre on the ground, including on moderate slopes.
    vec2 centre=projected.xy/radius;
    vec2 edge=q-centre;
    // Strengthening the centre alone saturates at black. Spread the shade
    // over the crown and into its gaps as the last cascade fades instead.
    float farWeight=smoothstep(320.,680.,length(root-uCameraPos));
    float cover=1.-smoothstep(.32+.20*farWeight,1.66+.48*farWeight,length(edge));
    float receive=1.-smoothstep(.28,.92,height);
    float canopy=.82*blend*cover*receive;
    return projected.z*(contact+(1.-contact)*canopy);
}
#endif

// Both atlas LODs have the same silhouette and lighting. Estimate a rounded
// crown's exposed rim, dark interior and backlit side before atmospheric fog.
float crownLight(uint id,vec2 uv,vec3 axis,vec3 view) {
    vec2 q=2.*uv-1.;
    if ((id&1u)!=0u) {
        vec2 radial=axis.xz*q.x+vec2(axis.z,-axis.x)*q.y;
        float core=1.-smoothstep(.04,.90,dot(radial,radial));
        return clamp(.89-.21*core+.33*dot(radial,kSunDir.xz),.49,1.06);
    }
    float flank=dot(cross(vec3(0,1,0),axis),kSunDir);
    float back=dot(view.xz,kSunDir.xz);
    float lower=1.-smoothstep(.27,.98,uv.y);
    float core=1.-smoothstep(.0,.82,abs(q.x));
    return clamp(.91-.24*lower-.115*core+.31*flank*q.x+.19*back,.38,1.08);
}
