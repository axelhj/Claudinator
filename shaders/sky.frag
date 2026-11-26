#version 460 core
// Background sky, drawn after the opaque scene into the pixels it left empty (depth test):
// analytic sky (common.glsl), the sun disc and the cloud layer (clouds.glsl).
#include "common.glsl"
#include "clouds.glsl"

in vec2 vNdc;

uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;
uniform vec2 uRenderOrigin;  // world xz of the render-space origin
uniform float uCloudTime;    // seconds on the cloud clock

out vec4 oColor;

void main() {
    vec4 far = uInvViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(far.xyz / far.w - uCameraPos);
    vec3 sky = skyRadiance(dir);
    // Sun disc, ~0.5 degrees across with a soft limb.
    vec3 c = sky + kSunColor * 40.0 * smoothstep(0.999985, 0.999992, dot(dir, kSunDir));
    if (dir.y > 0.01) {
        // A random step offset per pixel turns banding into fine grain.
        uvec2 q = uvec2(gl_FragCoord.xy);
        uint hsh = (q.x * 1973u + q.y * 9277u) * 26699u;
        hsh ^= hsh >> 15; hsh *= 0x2c1b3c6du; hsh ^= hsh >> 12;
        float jitter = float(hsh & 0xffffu) / 65536.0;
        vec3 origin = vec3(uRenderOrigin.x, 0.0, uRenderOrigin.y) + uCameraPos;
        vec4 clouds = marchClouds(origin, dir, uCloudTime, jitter);
        // Far clouds fade into the horizon haze.
        float t0 = (kCloudBase - origin.y) / dir.y;
        float haze = smoothstep(0.02, 0.25, dir.y) * exp(-t0 / 14000.0);
        c = mix(sky, c * clouds.a + clouds.rgb, haze);
    }
    oColor = vec4(c, 1.0);
}
