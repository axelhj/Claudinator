#version 460 core
#include "draw.glsl"
                                                                                        
                                                                     
#include "common.glsl"

layout(binding = 0) uniform sampler2D uHdr;

layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 oColor;

layout(constant_id = 0) const bool kSrgbAttachment = false;
layout(constant_id = 1) const bool kScaled = false;

                                                          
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

                                                                                        
                                                                                       
                                                         
vec3 grade(vec3 c) {
    float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b)), chroma = hi - lo;
    float hue = 0.0;                               
    if (chroma > 1e-5) {
        if (hi == c.r) hue = mod((c.g - c.b) / chroma, 6.0) / 6.0;
        else if (hi == c.g) hue = ((c.b - c.r) / chroma + 2.0) / 6.0;
        else hue = ((c.r - c.g) / chroma + 4.0) / 6.0;
    }
    float foliage = smoothstep(0.13, 0.2, hue) * (1.0 - smoothstep(0.4, 0.47, hue));
    float sky = smoothstep(0.47, 0.53, hue) * (1.0 - smoothstep(0.68, 0.75, hue));
    float warm = 1.0 - smoothstep(0.05, 0.12, min(hue, 1.0 - hue));
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    // Retain blue skies. Compress strong colours more gently in shade.
    float vivid = smoothstep(0.08, 0.48, chroma);
    float strength = 1.06 - 0.17 * foliage - 0.12 * sky + 0.015 * warm;
    c = mix(vec3(l), c, strength - 0.075 * vivid);
    c = max(c, 0.0);
    c *= mix(vec3(1.0), vec3(1.0, 1.01, 0.96), foliage * 0.5);
    c = mix(c, c * c * (3.0 - 2.0 * c), 0.36);
    float s = (1.0 - l) * (1.0 - l), h = l * l;
    c *= mix(vec3(1.0), vec3(0.9, 0.97, 1.1), s * 0.8) * mix(vec3(1.0), vec3(1.08, 1.02, 0.88), h * 0.8);
    return clamp(c, 0.0, 1.0);
}

vec3 linearToSrgb(vec3 c) {
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

vec3 sceneColour(vec2 uv) {
    if (!kScaled) return texelFetch(uHdr, ivec2(gl_FragCoord.xy), 0).rgb;
    ivec2 size = textureSize(uHdr, 0);
    vec2 sampleAt = uv * vec2(size) - .5;
    ivec2 lo = ivec2(floor(sampleAt)), hi = lo + 1;
    vec2 f = fract(sampleAt);
    lo = clamp(lo, ivec2(0), size - 1);
    hi = clamp(hi, ivec2(0), size - 1);
    vec3 top = mix(texelFetch(uHdr, lo, 0).rgb, texelFetch(uHdr, ivec2(hi.x, lo.y), 0).rgb, f.x);
    vec3 bottom = mix(texelFetch(uHdr, ivec2(lo.x, hi.y), 0).rgb, texelFetch(uHdr, hi, 0).rgb, f.x);
    return mix(top, bottom, f.y);
}

void main() {
    vec2 uv = vNdc * .5 + .5;
    vec3 c = grade(acesFitted(sceneColour(uv) * kExposure));
    c *= 1.0 - 0.22 * dot(uv - 0.5, uv - 0.5) * 2.0;             
    float low = 1.0 - smoothstep(0.0, 0.4, uHealth.x);
    c = mix(c, vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), 0.82 * low);
    c *= (1.0 - low * smoothstep(0.14, 0.66, length(uv - 0.5)) * 0.65) * (1.0 - uHealth.y);
    if (kSrgbAttachment) {
        oColor = vec4(c, 1.0);
        return;
    }
    oColor = vec4(linearToSrgb(c), 1.0);
}
