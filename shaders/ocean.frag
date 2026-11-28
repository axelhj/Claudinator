#version 460 core
// Sea surface over the opaque scene. Waves are only in the normal: a sum of directional sine
// waves with deep-water speeds, each faded out once it is shorter than a few pixels (the far
// sea turns into a rougher mirror instead of aliasing). Fresnel mixes sky reflection (env
// cubemap) with light scattered in the water; the scene behind is seen through water whose
// thickness comes from the copied scene depth, red fading first. Foam where it is shallow.
// Dual-source blending: final = oColor + (1 - oOpacity) * scene, per channel.
#include "common.glsl"
#include "clouds.glsl"

in vec3 vWorldPos;

uniform vec3 uCameraPos;
uniform vec2 uRenderOrigin;  // world xz of the render-space origin
uniform float uTime;         // seconds
uniform float uCloudTime;    // seconds on the cloud clock (clouds.glsl)
uniform mat4 uInvViewProj;
layout(binding = 2) uniform samplerCube uEnvMap;
layout(binding = 5) uniform sampler2D uSceneDepth;  // resolved opaque depth

layout(location = 0, index = 0) out vec4 oColor;
layout(location = 0, index = 1) out vec4 oOpacity;

const int kWaves = 20;
const float kWind = 0.6;                               // radians, mean wave direction
const vec3 kExtinction = vec3(0.32, 0.075, 0.06);      // per metre of water
const vec3 kScatter = vec3(0.012, 0.045, 0.05);        // in-scattering "albedo" of deep water

float hash1(float n) { return fract(sin(n * 12.9898) * 43758.5453); }

float hash2(ivec2 c) {  // integer hash: exact at any world position
    uint h = uint(c.x) * 0x8da6b343u ^ uint(c.y) * 0xd8163841u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return float(h) / 4294967296.0;
}

float valueNoise(vec2 p) {
    vec2 f = fract(p);
    ivec2 i = ivec2(floor(p));
    f = f * f * (3.0 - 2.0 * f);
    float a = hash2(i), b = hash2(i + ivec2(1, 0));
    float c = hash2(i + ivec2(0, 1)), d = hash2(i + ivec2(1, 1));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// Surface slope (dy/dx, dy/dz) at world xz; `footprint` = metres per pixel. `lost` returns how
// much steepness was faded out, which becomes roughness.
vec2 waveSlope(vec2 p, float footprint, out float lost) {
    vec2 slope = vec2(0.0);
    lost = 0.0;
    float len = 60.0;
    for (int i = 0; i < kWaves; ++i, len *= 0.82) {
        float k = 2.0 * PI / len;
        float angle = kWind + (hash1(float(i) + 0.5) - 0.5) * 2.8;
        vec2 d = vec2(cos(angle), sin(angle));
        // amplitude * k: long swells stay gentle (they would read as stripes), chop is steeper
        float steep = mix(0.05, 0.14, float(i) / float(kWaves - 1)) *
                      (0.6 + 0.4 * hash1(float(i) + 7.5));
        float fade = smoothstep(2.0, 5.0, len / footprint);
        float phase = k * dot(d, p) - sqrt(9.81 * k) * uTime + 6.2832 * hash1(float(i) + 3.1);
        slope += steep * fade * cos(phase) * d;
        lost += steep * (1.0 - fade);
    }
    // Drifting noise chop breaks up the regular crests of the sines.
    for (int o = 0; o < 2; ++o) {
        float cell = o == 0 ? 9.0 : 3.5;
        float fade = smoothstep(2.0, 5.0, cell / footprint);
        vec2 q = p / cell + uTime * (o == 0 ? vec2(0.05, 0.03) : vec2(-0.04, 0.07));
        const float e = 0.05;
        float c = valueNoise(q);
        vec2 g = vec2(valueNoise(q + vec2(e, 0.0)) - c, valueNoise(q + vec2(0.0, e)) - c) / e;
        slope += 0.05 * fade * g;
        lost += 0.05 * (1.0 - fade);
    }
    return slope;
}

// The opaque scene point behind this pixel, in render space.
vec3 scenePosition() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    float d = texelFetch(uSceneDepth, px, 0).r;
    if (d <= 0.0) return vWorldPos - normalize(uCameraPos - vWorldPos) * 1e4;  // open sea
    vec2 uv = (vec2(px) + 0.5) / vec2(textureSize(uSceneDepth, 0));
    vec4 h = uInvViewProj * vec4(uv * 2.0 - 1.0, d, 1.0);  // reversed Z, clip z in [0, 1]
    return h.xyz / h.w;
}

void main() {
    vec2 world = vWorldPos.xz + uRenderOrigin;
    vec3 toCam = uCameraPos - vWorldPos;
    float dist = length(toCam);
    vec3 v = toCam / dist;
    float footprint = max(length(fwidth(vWorldPos.xz)), 1e-3);

    float lost;
    vec2 s = waveSlope(world, footprint, lost);
    vec3 n = normalize(vec3(-s.x, 1.0, -s.y));
    if (dot(n, v) < 0.02) n = normalize(n + v * (0.02 - dot(n, v)));  // no back-facing normals
    float roughness = clamp(0.03 + 0.6 * lost, 0.03, 0.4);

    // How much water the eye looks through, and how deep it is under the scene point.
    vec3 scene = scenePosition();
    float thickness = max(length(scene - uCameraPos) - dist, 0.0);
    float depth = max(-scene.y, 0.0);
    vec3 T = exp(-kExtinction * thickness);

    // Sky reflection (the reflected ray never dips below the horizon) and the sun's glint.
    float NdotV = max(dot(n, v), 1e-3);
    float F = 0.02 + 0.98 * pow(1.0 - NdotV, 5.0);
    vec3 r = reflect(-v, n);
    r.y = abs(r.y);
    vec3 reflection = textureLod(uEnvMap, r, roughness * 6.0).rgb;
    vec3 h = normalize(kSunDir + v);
    float a = max(roughness, 0.06);
    a *= a;
    float NdotH = max(dot(n, h), 0.0), NdotL = max(dot(n, kSunDir), 0.0);
    float D = a * a / (PI * pow(NdotH * NdotH * (a * a - 1.0) + 1.0, 2.0));
    float cloud = cloudShadow(vec3(world.x, 0.0, world.y), uCloudTime);
    vec3 glint = kSunColor * kSunIlluminance * cloud * NdotL * D * F / max(4.0 * NdotV, 1e-3);

    // Light scattered back out of the water body.
    vec3 light = kSunColor * kSunIlluminance * cloud * kSunDir.y + PI * skyRadiance(vec3(0.0, 1.0, 0.0));
    vec3 body = kScatter * light / PI;

    // Foam: a ragged rim at the waterline, and broken surf lines that roll in over the shallows
    // (bands of equal depth moving shoreward, fading out by 1.5 m).
    // Grain averages to 0.5 where its cells get smaller than a pixel (no sparkle from afar).
    float coarse = valueNoise(world * 1.3 + vec2(uTime * 0.15, 0.0));
    float fine = valueNoise(world * 4.1 - vec2(0.0, uTime * 0.2));
    float grain = 0.6 * mix(coarse, 0.5, smoothstep(0.2, 0.7, footprint)) +
                  0.4 * mix(fine, 0.5, smoothstep(0.06, 0.2, footprint));
    float rim = 1.0 - smoothstep(0.0, 0.06 + 0.1 * grain, depth);
    float wave = fract(depth * 2.2 + uTime * 0.12 + 0.3 * valueNoise(world * 0.02));
    float surf = smoothstep(0.82, 0.97, wave) * (1.0 - smoothstep(0.3, 1.5, depth));
    surf *= smoothstep(0.35, 0.65, valueNoise(world * 0.05 + uTime * 0.02));  // broken crests
    float foam = clamp(rim * smoothstep(0.2, 0.5, grain) + surf * smoothstep(0.4, 0.75, grain),
                       0.0, 1.0) * 0.9;
    vec3 foamColor = vec3(0.85) * (kSunColor * kSunIlluminance * cloud * max(dot(n, kSunDir), 0.0) +
                                   PI * skyRadiance(vec3(0.0, 1.0, 0.0))) / PI;

    vec3 water = F * reflection + glint + (1.0 - F) * body * (1.0 - T);
    vec3 through = (1.0 - F) * T;  // fraction of the scene behind that still shows
    vec3 color = mix(water, foamColor, foam);
    through *= 1.0 - foam;

    // Height fog over the whole composite.
    float fog = fogAmount(uCameraPos, vWorldPos);
    oColor = vec4(nightLight(mix(color, skyRadiance(-v), fog)), 1.0);
    oOpacity = vec4(1.0 - (1.0 - fog) * through, 1.0);
}
