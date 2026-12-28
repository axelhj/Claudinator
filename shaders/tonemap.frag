#version 460 core
#include "draw.glsl"
                                                                                        
                                                                     
#include "common.glsl"

layout(binding = 0) uniform sampler2D uHdr;

layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 oColor;

layout(constant_id = 0) const bool kSrgbAttachment = false;

                                                          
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

// Compress bright highlights while filtering, then recover linear HDR for grading.
vec4 sceneTap(ivec2 p, ivec2 last) {
    vec3 c = texelFetch(uHdr, clamp(p, ivec2(0), last), 0).rgb;
    c = clamp(c, 0., 65000.); // Handle an overflowing specular peak without spreading NaNs.
    return vec4(c, 1.) / (1. + dot(c, vec3(.2126, .7152, .0722)));
}

vec3 sceneColour(vec2 uv) {
    bool scaled = uSceneSize.x > 0;
    ivec2 size = scaled ? uSceneSize : textureSize(uHdr, 0);
    vec2 sampleAt = scaled ? uv * vec2(size) : gl_FragCoord.xy;
    ivec2 p = ivec2(sampleAt), last = size - 1;
    vec4 c = sceneTap(p, last);
    vec4 left = sceneTap(p - ivec2(1,0), last), right = sceneTap(p + ivec2(1,0), last);
    vec4 up = sceneTap(p - ivec2(0,1), last), down = sceneTap(p + ivec2(0,1), last);

    // The compressed luminance is 1 - alpha. Opposite neighbours differ
    // on both axes at stairsteps but on only one axis at straight edges.
    vec4 values = vec4(left.a, right.a, up.a, down.a);
    vec2 low = min(values.xy, values.zw), high = max(values.xy, values.zw);
    float lo = min(low.x, low.y), hi = max(high.x, high.y);
    float span = max(hi, c.a) - min(lo, c.a);
    vec2 change = abs(vec2(left.a - right.a, up.a - down.a));
    float corner = min(change.x, change.y);
    float speckle = max(max(c.a - hi, lo - c.a), 0.);
    float edge = smoothstep(.012, .062, span) / max(span, .001);
    float blend = edge * (.42 * corner + .24 * speckle);
    vec4 filtered = mix(c, .25 * (left + right + up + down), blend);
    if (edge > 0.) {
        // Follow a shallow edge for two pixels in each direction. This
        // extends coverage beyond just the corner of each stair step.
        ivec2 along = change.x > change.y ? ivec2(0,2) : ivec2(2,0);
        vec4 sides = .5 * (sceneTap(p - along, last) + sceneTap(p + along, last));
        filtered += (sides - c) * (.14 * edge * max(change.x, change.y));
    }
    if (scaled) {
        // Reuse the cross for upscaling. At the boundary between two
        // source pixels the bilinear filter already covers both sides.
        vec2 delta = fract(sampleAt) - .5;
        vec4 x = delta.x > 0. ? right : left, y = delta.y > 0. ? down : up;
        vec4 xy = sceneTap(p + ivec2(sign(delta)), last);
        vec2 t = abs(delta);
        vec2 f = mix(t, smoothstep(vec2(0.), vec2(1.), t), .24);
        vec4 linear = mix(mix(c, x, f.x), mix(y, xy, f.x), f.y);
        filtered = linear + (filtered - c) * (1. - 2. * max(t.x, t.y));
    }
    return filtered.rgb / max(filtered.a, 1.e-6);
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
