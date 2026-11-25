// Shared shader code. Included with #include "common.glsl" (never has #version).
// Lighting is in linear HDR units; tonemap.frag maps it to the display.

const float PI = 3.14159265;

// Direction toward the sun. Shadow cascades are fitted on the CPU: keep shadow::kSunDir
// (src/shadow.hpp) in sync.
const vec3 kSunDir = normalize(vec3(0.45, 0.8, 0.3));
const vec3 kSunColor = vec3(1.0, 0.95, 0.85);
const float kSunIlluminance = 7.0;  // irradiance on a surface facing the sun

const vec3 kSkyZenith = vec3(0.10, 0.27, 0.78);
const vec3 kSkyHorizon = vec3(0.62, 0.76, 0.92);
const vec3 kGroundBounce = vec3(0.16, 0.15, 0.12);  // ambient light from below

const float kFogDensity = 4.5e-4;  // per metre at y = 0
const float kFogFalloff = 1.0 / 150.0;  // density halves every ~104 m of height

const float kExposure = 1.0;

// Placeholder sky (analytic sky in step 1c): zenith/horizon gradient plus a sun glow.
// Fog uses it too, so fogged geometry fades into the sky behind it.
vec3 skyColor(vec3 dir) {
    float up = max(dir.y, 0.0);
    vec3 c = mix(kSkyHorizon, kSkyZenith, 1.0 - pow(1.0 - up, 3.0));
    float s = max(dot(dir, kSunDir), 0.0);
    return c + kSunColor * (0.25 * pow(s, 8.0) + 0.6 * pow(s, 64.0));
}

// Hemisphere ambient for a surface facing `n` (SH ambient in step 1c).
vec3 ambientIrradiance(vec3 n) {
    return mix(kGroundBounce, 0.5 * (kSkyZenith + kSkyHorizon), n.y * 0.5 + 0.5);
}

// Fraction of light lost to height fog between the camera and a point.
// Density is kFogDensity * exp(-kFogFalloff * y), integrated along the ray.
float fogAmount(vec3 camPos, vec3 worldPos) {
    vec3 d = worldPos - camPos;
    float dist = length(d);
    float dy = d.y * kFogFalloff;
    // Mean of exp(-falloff * y) along the ray; the limit is 1 for a level ray.
    float mean = abs(dy) < 1e-4 ? 1.0 - 0.5 * dy : (1.0 - exp(-dy)) / dy;
    float optical = kFogDensity * exp(-kFogFalloff * camPos.y) * mean * dist;
    return 1.0 - exp(-optical);
}

vec3 applyFog(vec3 color, vec3 camPos, vec3 worldPos) {
    vec3 dir = normalize(worldPos - camPos);
    return mix(color, skyColor(dir), fogAmount(camPos, worldPos));
}
