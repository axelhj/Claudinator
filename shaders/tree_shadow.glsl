#ifdef PBR_ALPHA_TARGET
float rootShadow(vec3 root,float radius) {
    float depth = texelFetch(uOccupiedDepth,ivec2(gl_FragCoord.xy),0).r;
    if (depth <= 0.) discard;
    vec2 ndc = gl_FragCoord.xy * 2. / vec2(textureSize(uOccupiedDepth,0)) - 1.;
    vec4 p = uInvViewProj * vec4(ndc,depth,1.);
    vec3 delta = p.xyz / p.w - root;
    float r = length(delta.xz) / radius;
    float height = abs(delta.y) / radius;
    if (r >= 1. || height > .38) discard;
    float dist = length(uCameraPos-root);
    float strength = mix(.29,.55,smoothstep(120.,310.,dist));
    return strength * (1.-smoothstep(.0,1.,r)) * (1.-smoothstep(.12,.38,height))
           * (1.-treeCanopyBlend(dist));
}
#endif
