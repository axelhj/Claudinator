#version 460 core
// Background sky, drawn first with depth test off. Placeholder gradient until step 1c.
#include "common.glsl"

in vec2 vNdc;

uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;

out vec4 oColor;

void main() {
    vec4 far = uInvViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(far.xyz / far.w - uCameraPos);
    vec3 c = skyColor(dir);
    if (dot(dir, kSunDir) > 0.99999) c += kSunColor * 40.0;  // sun disc, ~0.5 degrees across
    oColor = vec4(c, 1.0);
}
