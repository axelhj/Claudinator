                                                                                     
                                                                                              
layout(BUFFER_SET std140, binding = 7) uniform Daylight {
    vec4 uDaylight;
};

                                                                                             
                                                                                           
vec3 nightLight(vec3 c) {
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    return mix(c, lum * vec3(0.5, 0.65, 1.0), 0.75 * uDaylight.y) * uDaylight.x;
}
