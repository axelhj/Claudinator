#version 460 core
#include "draw.glsl"

layout(binding = 5) uniform sampler2D uDepth;
layout(location = 0) out vec4 oColour;

// Reversed depth is affine across planar surfaces. Opposite slopes cancel,
// even on a steep hill. A wall meeting the ground leaves a positive angle.
// Reject pairs across gaps so street furniture cannot shadow a distant wall.
float contactPair(ivec2 pixel, float centre, float metres, float pixels, ivec2 offset) {
    ivec2 lo = pixel - offset, hi = pixel + offset;
    if (any(lessThan(min(lo, hi), ivec2(0))) || any(greaterThanEqual(max(lo, hi), uSceneSize))) return 0.;
    vec2 taps = vec2(texelFetch(uDepth, lo, 0).r, texelFetch(uDepth, hi, 0).r);
    vec2 delta = taps - centre;
    vec2 separation = metres * abs(delta) / max(taps + uViewProj[2][2], vec2(1e-6));
    // A close pair crossing a silhouette can have a large depth
    // jump. Keep the wide support on the outer taps but shrink the
    // inner range to avoid drawing a second outline behind people.
    float radius=length(vec2(offset));
    float near=1.-smoothstep(.054,.29+.019*radius,max(separation.x,separation.y));
    vec2 slope=delta*(pixels/radius);
    vec2 angle = slope * inversesqrt(1. + slope * slope);
    // A flat slope sampled in the fallback D16 attachment can differ by one
    // depth unit after rounding. Keep that error out of the angular estimate.
    float reliable = smoothstep(1.05, 2., (delta.x + delta.y) * 65535.);
    return near * reliable * clamp(angle.x + angle.y - .035, 0., 1.);
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float d = texelFetch(uDepth, pixel, 0).r;
    if (d <= 0.) discard;
    float inv = 1. / (d + uViewProj[2][2]);
    float metres = inv * uViewProj[3][2];
    if (metres >= 50.) discard;
    float focal = .5 * abs(uViewProj[1][1]) * float(uSceneSize.y);
    float pixels = focal * inv;
    // Stagger the projected distances on both axes to soften visible
    // bands where the taps cross a straight wall or furniture edge.
    const ivec2 taps[8] = ivec2[8](ivec2(1,0), ivec2(0,1), ivec2(2,2), ivec2(-2,2),
                                  ivec2(4,1), ivec2(-1,4), ivec2(6,-3), ivec2(3,6));
    float shade = 0.;
    for (int i = 0; i < 8; ++i) shade += contactPair(pixel, d, metres, pixels, taps[i]);
    shade *= .065;
    // At arm's length the inner ring reaches only a couple of centimetres.
    // Fade in broader support by ground scale. Fixed taps avoid jumps when
    // a camera movement would otherwise round a sample to a new pixel.
    float close = 1. - smoothstep(.007, .021, metres / focal);
    if (close > 0.) {
        const ivec2 outer[4] = ivec2[4](ivec2(8,-5), ivec2(5,8), ivec2(11,14), ivec2(-14,11));
        float broad = 0.;
        for (int i = 0; i < 4; ++i) broad += contactPair(pixel, d, metres, pixels, outer[i]);
        shade += .072 * close * broad;
    }
    float opacity = (1. - smoothstep(25., 50., metres)) * shade;
    oColour = vec4(0., 0., 0., opacity);
}
