float crownLight(uint id,vec2 uv,vec3 axis,vec3 view) {
    vec2 q=2.*uv-1.;
    if ((id&1u)!=0u) {
        vec2 radial=axis.xz*q.x+vec2(axis.z,-axis.x)*q.y;
        float core=1.-smoothstep(.04,.90,dot(radial,radial));
        uint model=(id>>1u)&127u;
        bool pine=(model>=8u && model<=10u) || model==12u || (model>=18u && model<=20u);
        float exposure=pine ? mix(.74,.97,uWeather.z) : model>=5u && model<=7u ? 1. : .94;
        return exposure*clamp(.89-.21*core+.33*dot(radial,kSunDir.xz),.49,1.06);
    }
    float flank=dot(cross(vec3(0,1,0),axis),kSunDir);
    float back=dot(view.xz,kSunDir.xz);
    float lower=1.-smoothstep(.27,.98,uv.y);
    float core=1.-smoothstep(.0,.82,abs(q.x));
    return clamp(.91-.24*lower-.115*core+.31*flank*q.x+.19*back,.38,1.08);
}

vec3 atlasLight(vec3 albedo,vec3 geomN,vec3 v,float distanceToCamera,float cloud,vec3 tint,uint id) {
    vec3 colour = tint * albedo;
    if (uWeather.x > .001) colour = frostedCrown(colour, albedo,id);
    float sun = mix(1.,kSunIlluminance / 7.,.69);
    float shade = 1.;
    if ((uDebugOff & 1u)==0u && distanceToCamera<160.) {
        float lit = sunShadow(vWorldPos + kSunDir*2.5,kSunDir);
        shade -= .29*sun*(1.-lit)*(1.-smoothstep(100.,160.,distanceToCamera));
    }
    colour *= (1.-.16*uWeather.y)*sun*shade*mix(1.,cloud,.50);
    colour *= crownLight(id,vUv,geomN,v);
    return colour;
}
