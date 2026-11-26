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
    vec3 c = skyRadiance(dir);
    // Sun disc, ~0.5 degrees across with a soft limb.
    c += kSunColor * 40.0 * smoothstep(0.999985, 0.999992, dot(dir, kSunDir));
    if (dir.y > 0.0) {
        // Flat layer at the cloud base, lit like a bright Lambert surface.
        float t = (kCloudBase - uCameraPos.y) / dir.y;
        vec2 xz = uRenderOrigin + uCameraPos.xz + dir.xz * t;
        float coverage = cloudCoverage(xz, uCloudTime);
        vec3 lit = 0.85 / PI * (kSunColor * kSunIlluminance * kSunDir.y +
                                PI * skyRadiance(vec3(0.0, 1.0, 0.0)));
        float haze = smoothstep(0.02, 0.2, dir.y);
        c = mix(c, lit, smoothstep(0.0, 0.4, coverage) * haze);
    }
    oColor = vec4(c, 1.0);
}
