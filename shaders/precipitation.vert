#version 460 core
#include "draw.glsl"
#include "daylight.glsl"
#include "noise.glsl"

layout(location = 0) out vec2 vUv;
layout(location = 1) flat out vec4 vColour;

float random01(uint salt) {
    return float(mixBits(uint(instanceIndex) + salt * 0x9e3779b9u)) * (1.0 / 4294967296.0);
}

void main() {
    const vec2 corners[6] = vec2[](vec2(-1,-1), vec2(1,-1), vec2(1,1), vec2(-1,-1), vec2(1,1), vec2(-1,1));
    vUv = corners[vertexIndex];
    float scale = random01(1u);
    bool snow = random01(2u) * (uWeather.y + uWeather.w) < uWeather.w;
    vec3 seed = vec3(random01(3u), random01(4u), random01(5u));
    // Integer crossings per 256 s keep the wrap continuous and the streaks
    // in the same air mass when the player turns or drives past them.
    vec3 cycles = snow ? vec3(8., -floor(7. + 10. * scale), 3.)
                       : vec3(17., -floor(90. + 48. * scale), 7.);
    vec3 centre = (fract(seed + cycles * (uTime / 256.) - uCameraPos / 36.) - .5) * 36.;
    if (snow) {
        float phase = (seed.z + uTime * (37. / 256.)) * 6.2831853;
        centre.xz += vec2(.42 * sin(phase), .3 * cos(phase + seed.x * 6.));
    }
    float d = length(centre);
    float fade = smoothstep(uNearFar.x, uNearFar.x + 1.4, d) * (1. - smoothstep(11., 17., d));
    float pixel = d / max(float(uSceneSize.y), 1.);
    vec2 projected = vec2(dot(cycles, uRight), dot(cycles, uUp));
    float speed = length(projected);
    vec2 along = speed > .001 ? projected / speed : vec2(0.,1.);
    float radius = snow ? mix(.009, .029, scale) : .005;
    float width = max(radius, pixel * 1.15);
    float halfLength = snow ? width : max(width, min(speed * .0014, d * .041));
    vec2 point = along * (vUv.y * halfLength) + vec2(-along.y, along.x) * (vUv.x * width);
    gl_Position = uViewProj * vec4(centre + uRight * point.x + uUp * point.y, 1.);
    float density = 1. - smoothstep(uNearFar.y - .16, uNearFar.y, float(instanceIndex) / 18000.);
    float alpha = (snow ? .77 : .24) * fade * density * (radius / width);
    vec3 colour = snow ? vec3(1.05, 1.12, 1.22) : vec3(.69, .79, .92);
    vColour = vec4(mix(nightLight(colour), colour, .18), alpha);
}
