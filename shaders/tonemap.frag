#version 460 core
                                                                                        
                                                                     
#include "common.glsl"

layout(binding = 0) uniform sampler2DMS uHdr;

out vec4 oColor;
uniform vec2 uHealth;
uniform vec2 uOutputSize, uJitter;
uniform bool uHistoryReady;
uniform mat4 uPreviousClip;
layout(binding = 1) uniform sampler2DMS uDepth;
layout(binding = 2) uniform sampler2D uHistory;

float depthCode(float z) {
    return clamp(1.0 + log2(max(z, 1e-8)) / 25.0, 0.0, 1.0);
}

                                                          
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
    c = mix(vec3(l), c, 1.0 - 0.5 * foliage - 0.55 * sky + 0.15 * warm);
    c = max(c, 0.0);
    c *= mix(vec3(1.0), vec3(1.07, 0.98, 0.84), foliage * 0.7);                        
    c = mix(c, c * c * (3.0 - 2.0 * c), 0.45);             
    float s = (1.0 - l) * (1.0 - l), h = l * l;
    c *= mix(vec3(1.0), vec3(0.9, 0.97, 1.1), s * 0.8) * mix(vec3(1.0), vec3(1.08, 1.02, 0.88), h * 0.8);
    return clamp(c, 0.0, 1.0);
}

vec3 linearToSrgb(vec3 c) {
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

vec3 resolve(ivec2 p) {
    p = clamp(p, ivec2(0), textureSize(uHdr) - 1);
    int n = textureSamples(uHdr);
    vec3 sum = vec3(0.0);
    for (int i = 0; i < n; ++i) sum += acesFitted(texelFetch(uHdr, p, i).rgb * kExposure);
    return sum / float(n);
}
void main() {
    vec2 uv = gl_FragCoord.xy / uOutputSize;
    vec2 texel = uv * vec2(textureSize(uHdr)) + uJitter - 0.5;
    ivec2 nearest = clamp(ivec2(floor(texel + 0.5)), ivec2(0), textureSize(uHdr) - 1);
    bool scaled = any(notEqual(ivec2(uOutputSize), textureSize(uHdr)));
    float depth = scaled ? texelFetch(uDepth, nearest, 0).r : 1.0;
    ivec2 base = ivec2(floor(texel));
    vec3 c;
    if (!scaled) c = resolve(ivec2(gl_FragCoord.xy));
    else {
        vec2 f = fract(texel);
        f = mix(f, smoothstep(vec2(0), vec2(1), f), 0.75);
        c = mix(mix(resolve(base), resolve(base + ivec2(1,0)), f.x),
                mix(resolve(base + ivec2(0,1)), resolve(base + ivec2(1)), f.x), f.y);
    }
    c = grade(c);
    c *= 1.0 - 0.22 * dot(uv - 0.5, uv - 0.5) * 2.0;             
    float low = 1.0 - smoothstep(0.0, 0.4, uHealth.x);
    c = mix(c, vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), 0.82 * low);
    c *= (1.0 - low * smoothstep(0.14, 0.66, length(uv - 0.5)) * 0.65) * (1.0 - uHealth.y);
    c = linearToSrgb(c);
    // Reproject only distant opaque surfaces. Depth rejection protects revealed silhouettes.
    if (uHistoryReady && depth > 0.0 && depth < 0.0015) {
        vec4 prev = uPreviousClip * vec4(uv * 2.0 - 1.0, depth, 1.0);
        vec2 at = prev.xy / prev.w * 0.5 + 0.5;
        if (prev.w > 0.0 && all(greaterThan(at, vec2(0))) && all(lessThan(at, vec2(1)))) {
            vec4 old = texture(uHistory, at);
            float match = 1.0 - smoothstep(0.004, 0.009, abs(old.a - depthCode(prev.z / prev.w)));
            float error = max(abs(texel.x - nearest.x), abs(texel.y - nearest.y));
            float reuse = mix(0.08, 0.82, smoothstep(0.06, 0.45, error));
            c = mix(c, clamp(old.rgb, c - 0.20, c + 0.20), match * reuse);
        }
    }
    oColor = vec4(c, depthCode(depth));
}
