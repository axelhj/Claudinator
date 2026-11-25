#version 460 core
// Background sky, drawn first with depth test off: analytic sky (common.glsl) plus the sun disc.
#include "common.glsl"

in vec2 vNdc;

uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;

out vec4 oColor;

void main() {
    vec4 far = uInvViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(far.xyz / far.w - uCameraPos);
    vec3 c = skyRadiance(dir);
    // Sun disc, ~0.5 degrees across with a soft limb.
    c += kSunColor * 40.0 * smoothstep(0.999985, 0.999992, dot(dir, kSunDir));
    oColor = vec4(c, 1.0);
}
