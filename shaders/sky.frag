#version 460 core
                                                                                           
                                                                                          
#include "common.glsl"

in vec2 vNdc;

uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;

out vec4 oColor;

void main() {
    vec4 far = uInvViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(far.xyz / far.w - uCameraPos);
    vec3 sky = skyRadiance(dir);
                                                      
    vec3 c = nightLight(sky) + kSunColor * 40.0 * (1.0 - uDaylight.y) * smoothstep(0.999985, 0.999992, dot(dir, kSunDir));
    oColor = vec4(c, 1.0);
}
