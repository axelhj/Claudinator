// Shared shader code. Included with #include "common.glsl" (never has #version).
// Lighting is in linear HDR units; tonemap.frag maps it to the display.

const float PI = 3.14159265;

#include "daylight.glsl"

// Direction toward the sun. Shadow cascades are fitted on the CPU: keep shadow::kSunDir
// (src/shadow.hpp) in sync.
const vec3 kSunDir = normalize(vec3(0.45, 0.8, 0.3));
const vec3 kSunColor = vec3(1.0, 0.95, 0.85);
const float kSunIlluminance = 7.0;  // irradiance on a surface facing the sun

// Preetham analytic sky. Turbidity: 2 = very clear, 3 = clear, 6+ = hazy.
const float kTurbidity = 3.2;
const float kSkyScale = 0.055;  // Preetham luminance (kcd/m^2) -> our radiance units
const vec3 kGroundAlbedo = vec3(0.14, 0.14, 0.11);  // below the horizon in the sky bake

const float kFogDensity = 4.7e-4;  // per metre at y = 0
const float kFogFalloff = 1.0 / 150.0;  // density halves every ~104 m of height

const float kExposure = 0.85;  // a little under: a moodier day (tonemap.frag grades it)

const float kMaterialTile = 2.0;  // metres per material texture repeat (src/material_id.hpp)

// Perez sky distribution for (luminance Y, chromaticity x, y) in the three lanes.
vec3 perez(float cosTheta, float gamma, float cosGamma) {
    const float T = kTurbidity;
    vec3 A = vec3(0.1787, -0.0193, -0.0167) * T + vec3(-1.4630, -0.2592, -0.2608);
    vec3 B = vec3(-0.3554, -0.0665, -0.0950) * T + vec3(0.4275, 0.0008, 0.0092);
    vec3 C = vec3(-0.0227, -0.0004, -0.0079) * T + vec3(5.3251, 0.2125, 0.2102);
    vec3 D = vec3(0.1206, -0.0641, -0.0441) * T + vec3(-2.5771, -0.8989, -1.6537);
    vec3 E = vec3(-0.0670, -0.0033, -0.0109) * T + vec3(0.3703, 0.0452, 0.0529);
    return (1.0 + A * exp(B / cosTheta)) * (1.0 + C * exp(D * gamma) + E * cosGamma * cosGamma);
}

// Sky radiance seen along `dir` (no sun disc). Below the horizon it repeats the horizon, which
// is what fog and the background need. Everything depends only on constants, so the compiler
// folds the zenith terms.
vec3 skyRadiance(vec3 dir) {
    const float T = kTurbidity;
    float thetaS = acos(kSunDir.y);
    float chi = (4.0 / 9.0 - T / 120.0) * (PI - 2.0 * thetaS);
    float Yz = (4.0453 * T - 4.9710) * tan(chi) - 0.2155 * T + 2.4192;
    vec4 th = vec4(thetaS * thetaS * thetaS, thetaS * thetaS, thetaS, 1.0);
    float xz = T * T * dot(vec4(0.00166, -0.00375, 0.00209, 0.0), th) +
               T * dot(vec4(-0.02903, 0.06377, -0.03202, 0.00394), th) +
               dot(vec4(0.11693, -0.21196, 0.06052, 0.25886), th);
    float yz = T * T * dot(vec4(0.00275, -0.00610, 0.00317, 0.0), th) +
               T * dot(vec4(-0.04214, 0.08970, -0.04153, 0.00516), th) +
               dot(vec4(0.15346, -0.26756, 0.06670, 0.26688), th);

    float cosTheta = max(dir.y, 0.01);
    float cosGamma = clamp(dot(dir, kSunDir), -1.0, 1.0);
    vec3 Yxy = vec3(Yz, xz, yz) * perez(cosTheta, acos(cosGamma), cosGamma) /
               perez(1.0, thetaS, kSunDir.y);

    // xyY -> XYZ -> linear sRGB.
    float Y = Yxy.x * kSkyScale;
    vec3 XYZ = vec3(Yxy.y / Yxy.z * Y, Y, (1.0 - Yxy.y - Yxy.z) / Yxy.z * Y);
    const mat3 toRgb = mat3(3.2406, -0.9689, 0.0557,
                            -1.5372, 1.8758, -0.2040,
                            -0.4986, 0.0415, 1.0570);
    vec3 rgb = max(toRgb * XYZ, vec3(0.0));
    // Preetham tints a midday horizon pink; real haze there is near white.
    float haze = 1.0 - smoothstep(0.0, 0.3, cosTheta);
    return mix(rgb, vec3(Y), 0.8 * haze);
}

// Light leaving a flat Lambert ground lit by the sun and (roughly) the sky.
vec3 groundRadiance() {
    vec3 irradiance = kSunColor * kSunIlluminance * kSunDir.y + PI * skyRadiance(vec3(0, 1, 0));
    return kGroundAlbedo / PI * irradiance;
}

// Integrate denser low air along the view ray and add a broad, thinner layer
// so successive ridgelines read through haze even well above sea level.
float fogAmount(vec3 camPos, vec3 worldPos) {
    vec3 d = worldPos - camPos;
    float dist = length(d);
    float dy = abs(d.y) * kFogFalloff;
    // Integrate from the lower endpoint so downward rays cannot overflow the exponential.
    float mean = dy < 1e-4 ? 1.0 - 0.5 * dy : (1.0 - exp(-dy)) / dy;
    float low = kFogDensity * exp(-kFogFalloff * min(camPos.y, worldPos.y)) * mean;
    float high = 7.0e-5 * exp(-max(0.5 * (camPos.y + worldPos.y), 0.0) / 1700.0);
    float optical = (low + high) * dist;
    return 1.0 - exp(-optical);
}

vec3 fogRadiance(vec3 dir, float distance) {
    const vec3 blue = vec3(0.73, 0.94, 1.26);
    float tint = smoothstep(450.0, 3300.0, distance) * (1.0 - smoothstep(18000.0, 65000.0, distance));
    return skyRadiance(dir) * mix(vec3(1.0), blue, tint);
}
