#version 460 core
// Resolves the multisampled HDR target: tonemaps each sample (so bright/dark edges stay
// antialiased), averages, encodes sRGB and adds a little dither against banding.
#include "common.glsl"

layout(binding = 0) uniform sampler2DMS uHdr;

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

vec3 linearToSrgb(vec3 c) {
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    int n = textureSamples(uHdr);
    vec3 sum = vec3(0.0);
    for (int i = 0; i < n; ++i) sum += acesFitted(texelFetch(uHdr, p, i).rgb * kExposure);
    vec3 c = linearToSrgb(sum / float(n));
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    oColor = vec4(c + (noise - 0.5) / 255.0, 1.0);
}
