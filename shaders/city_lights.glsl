vec3 distantCityGlow(vec3 position) {
    vec2 local = position.xz;
    float urban = metroCover(local, dFdx(local), dFdy(local)).y;
    return vec3(.035, .022, .009) * urban * uDaylight.z;
}
