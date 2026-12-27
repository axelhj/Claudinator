#version 460 core
layout(early_fragment_tests) in;
#include "draw.glsl"
                                                                                           
                                                                                          
#include "common.glsl"

layout(location = 0) in vec2 vNdc;


layout(location = 0) out vec4 oColor;

void main() {
    vec4 far = uInvViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(far.xyz / far.w - uCameraPos);
    vec3 sky = skyRadiance(dir);
                                                      
    sky *= mix(vec3(1.0), vec3(0.8, 0.98, 1.18), uDaylight.w);
    vec3 c = nightLight(sky) + kSunColor * 40.0 * (1.0 - uDaylight.y) * (1.0 - smoothstep(.20, .76, uWeather.z)) * smoothstep(0.999985, 0.999992, dot(dir, kSunDir));
    oColor = vec4(c, 1.0);
}
