vec3 crownColour(vec2 uv,vec3 stand,vec3 pos) {
    bool jungle=stand.x<.01;
    uint model=jungle ? (stand.y<.14 ? 5u : stand.y<.71 ? 13u : 11u)
                      : min(20u,uint(stand.x*21.));
    uint side=min(15u,uint((jungle ? stand.z : stand.y)*16.));
    vec4 texel=texture(uImpostorAlbedo,vec3(uv,float(17u*model+side)));
    if (texel.a<.22) discard;
    vec3 ray=pos-uCameraPos;
    float range=length(ray);
    vec3 dir=ray/max(1.,range);
    vec3 tint=jungle ? mix(vec3(.49,.79,.84),vec3(.86,1.2,.74),.17+.66*stand.z)
                     : vec3(1.045,1.04,.98)*stand.z;
    vec3 colour=atlasLight(texel.rgb/texel.a,normalize(vNormal),-dir,range,
                           surfaceCloudShadow(pos),tint,model*2u);
    return nightLight(mix(colour,fogRadiance(dir,range),fogAmount(uCameraPos,pos)));
}
