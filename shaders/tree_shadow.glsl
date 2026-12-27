#ifdef PBR_ALPHA_TARGET
float rootShadow(vec3 root,vec2 size,vec3 projected) {
    float depth = texelFetch(uOccupiedDepth,ivec2(gl_FragCoord.xy),0).r;
    if (depth <= 0.) discard;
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
    float cover=1.-smoothstep(.19,1.34,length(edge));
    float receive=1.-smoothstep(.18,.38+.39*blend,height);
    float canopy=.71*blend*cover*receive;
    return projected.z*(contact+(1.-contact)*canopy);
}
#endif
