#version 460 core
// Resolves the multisampled HDR target: tonemaps each sample (so bright/dark edges stay
// antialiased), averages, grades it like film (grade()), encodes sRGB and adds grain.
#include "common.glsl"

layout(binding = 0) uniform sampler2DMS uHdr;
uniform float uTime;  // s, for the grain

out vec4 oColor;

// ACES filmic curve, Stephen Hill's fit of the RRT + ODT.
vec3 acesFitted(vec3 c) {
    const mat3 toAces = mat3(0.59719, 0.07600, 0.02840,
                             0.35458, 0.90834, 0.13383,
                             0.04823, 0.01566, 0.83777);
    const mat3 fromAces = mat3(1.60475, -0.10208, -0.00327,
                               -0.53108, 1.10813, -0.07276,
                               -0.07367, -0.00605, 1.07602);
    c = toAces * c;
    c = (c * (c + 0.0245786) - 0.000090537) / (c * (0.983729 * c + 0.4329510) + 0.238081);
    return clamp(fromAces * c, 0.0, 1.0);
}

// A film look, display-referred (0-1, linear): the sky's blues and the foliage's greens
// desaturated by half (greens toward olive; objects keep their deep colours, warm ones
// richer), an S-curve, cool shadows and warm highlights.
vec3 grade(vec3 c) {
    float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b)), chroma = hi - lo;
    float hue = 0.0;  // 0 red, 1/3 green, 2/3 blue
    if (chroma > 1e-5) {
        if (hi == c.r) hue = mod((c.g - c.b) / chroma, 6.0) / 6.0;
        else if (hi == c.g) hue = ((c.b - c.r) / chroma + 2.0) / 6.0;
        else hue = ((c.r - c.g) / chroma + 4.0) / 6.0;
    }
    float foliage = smoothstep(0.13, 0.2, hue) * (1.0 - smoothstep(0.4, 0.47, hue));
    float sky = smoothstep(0.47, 0.53, hue) * (1.0 - smoothstep(0.68, 0.75, hue));
    float warm = 1.0 - smoothstep(0.05, 0.12, min(hue, 1.0 - hue));
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(l), c, 1.0 - 0.5 * foliage - 0.55 * sky + 0.15 * warm);
    c = max(c, 0.0);
    c *= mix(vec3(1.0), vec3(1.07, 0.98, 0.84), foliage * 0.7);  // greens toward olive
    c = mix(c, c * c * (3.0 - 2.0 * c), 0.45);  // contrast
    float s = (1.0 - l) * (1.0 - l), h = l * l;
    c *= mix(vec3(1.0), vec3(0.9, 0.97, 1.1), s * 0.8) * mix(vec3(1.0), vec3(1.08, 1.02, 0.88), h * 0.8);
    return clamp(c, 0.0, 1.0);
}

float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }

vec3 linearToSrgb(vec3 c) {
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    int n = textureSamples(uHdr);
    vec3 sum = vec3(0.0);
    for (int i = 0; i < n; ++i) sum += acesFitted(texelFetch(uHdr, p, i).rgb * kExposure);
    vec3 c = grade(sum / float(n));
    vec2 uv = gl_FragCoord.xy / vec2(textureSize(uHdr));
    c *= 1.0 - 0.22 * dot(uv - 0.5, uv - 0.5) * 2.0;  // vignette
    c = linearToSrgb(c);
    // Film grain: new every 1/24 s, strongest in the mid-tones.
    float frame = floor(uTime * 24.0);
    float g = hash(gl_FragCoord.xy + frame * vec2(37.0, 17.0)) + hash(gl_FragCoord.xy * 1.37 + frame * vec2(11.0, 53.0)) - 1.0;
    float mid = 4.0 * dot(c, vec3(0.333)) * (1.0 - dot(c, vec3(0.333)));
    oColor = vec4(c + g * (0.02 + 0.025 * mid), 1.0);
}
