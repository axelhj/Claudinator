vec3 distantCityGlow(vec3 position) {
    vec2 world = position.xz + uRenderOrigin;
    float urban = metroCover(world, dFdx(world), dFdy(world)).y;
    return vec3(.035, .022, .009) * urban * uDaylight.z;
}
