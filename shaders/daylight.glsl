                                                                                     
                                                                                              
layout(BUFFER_SET std140, binding = 7) uniform Daylight {
    vec4 uDaylight;
    vec4 uWeather;
    float uSunshine;
    float uHourAngle;
    float uSkyGlow;
    float uCloudBreaks;
    vec4 uKeyLight;
    vec4 uSunDisk;
    vec4 uMoonDisk;
    vec4 uFacadeCount;
    vec4 uFacades[4 * 48];
};

                                                                                             
                                                                                           
vec3 nightLight(vec3 c) {
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    vec3 dull = mix(c, vec3(lum), .23) * vec3(.67, .74, .82);
    vec3 sky = mix(c, dull, uWeather.z);
    float nightFill = .112 * uWeather.x + .072 * uWeather.y * (1. - .6 * uWeather.x);
    float ambient = uDaylight.x + nightFill * uDaylight.y * uDaylight.y;
    vec3 shaded = mix(sky, lum * vec3(0.5, 0.65, 1.0), 0.75 * uDaylight.y) * ambient;
    float storm = max(uWeather.y, uWeather.w);
    float gain = .43 * uWeather.x + .68 * storm + .14 * uWeather.x * storm;
    return shaded * (1. + gain / (1. + 2.8 * lum * ambient));
}
