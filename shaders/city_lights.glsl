vec3 distantCityGlow(vec3 position) {
    vec2 local = position.xz;
    float urban = metroCover(local, dFdx(local), dFdy(local)).y;
    return vec3(.035, .022, .009) * urban * uDaylight.z;
}

// Some buildings lie outside a metro's broad skyglow footprint. Bounce
// the nearby window light back onto architectural finishes, with a warmer
// floor return on soffits and a cooler sky component on paving.
vec3 facadeBounce(uint material,vec3 diffuse,vec3 n,float occlusion,vec3 ray) {
    if (uDaylight.z<.001 || uMoving || uSkinBase>=0) return vec3(0.);
    bool wall=material>=2u && material<=9u;
    bool sidewalk=material==25u || material==26u;
    if (!wall && !sidewalk) return vec3(0.);
    float local=1.-smoothstep(6400.,90000.,dot(ray,ray));
    float moon=max(0.,dot(n,uKeyLight.xyz));
    float exposure=.74-.13*n.y+.19*moon;
    vec3 fill=mix(vec3(.092,.066,.049),vec3(.039,.046,.069),.39+.39*n.y+.18*moon);
    float ambient=uDaylight.y*uDaylight.z*(1.-.44*uSkyGlow);
    return fill*sqrt(max(vec3(0.),diffuse))*(ambient*occlusion*local*exposure);
}
