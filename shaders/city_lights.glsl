                                                                                
vec3 cityRoomLight(vec3 position, vec3 normal) {
    vec3 world = position + vec3(uRenderOrigin.x, 0, uRenderOrigin.y);
    vec2 facade = vec2(abs(normal.x) > abs(normal.z) ? world.z : world.x, world.y);
    vec2 room = floor((facade + .13) / vec2(3.6, 3.4));
    uint id = windowHash(uint(int(room.x)) * 73856093u ^ uint(int(room.y)) * 19349663u);
    float occupancy = step(windowRand(id, 17u), .24);
    float pixel = max(length(dFdx(facade)), length(dFdy(facade)));
    occupancy = mix(occupancy, .24, smoothstep(1.0, 4.0, pixel));
    vec3 warm = mix(vec3(1,.70,.38), vec3(.90,.91,1), windowRand(id, 18u) * .35);
    return warm * (.36 * occupancy) * uDaylight.z;
}

vec3 distantCityGlow(vec3 position) {
    vec2 world = position.xz + uRenderOrigin;
    float urban = metroCover(world, dFdx(world), dFdy(world)).y;
    return vec3(.035, .022, .009) * urban * uDaylight.z;
}
