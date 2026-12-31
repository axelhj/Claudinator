#version 460 core
#include "draw.glsl"
                                                                                               
                                                                                                 
                                                                                                  
                                                                                                 
#include "noise.glsl"

layout(location = 0) in vec2 vNdc;

layout(location = 0) out vec4 oCoverage;

                                                                               
float fbm(vec2 uv, int cells, int salt, int octaves) {
    float sum = 0.0, amp = 0.5, norm = 0.0;
    for (int o = 0; o < octaves; ++o, cells *= 2, amp *= 0.5) {
        sum += amp * periodicNoise(uv * float(cells), ivec2(cells), salt + o);
        norm += amp;
    }
    return sum / norm;
}

// Distance to a jittered cell centre makes round clusters with sharp
// channels between them. Restrict jitter so a 3x3 neighbourhood suffices.
float billow(vec2 uv, int cells, int seed) {
    vec2 p=uv*float(cells);
    ivec2 tile=ivec2(floor(p));
    float closest=2.;
    for (int j=-1;j<=1;++j)
        for (int i=-1;i<=1;++i) {
            ivec2 off=ivec2(i,j);
            vec2 jitter=vec2(hash(tile+off,ivec2(cells),seed),
                             hash(tile+off,ivec2(cells),seed+1));
            vec2 delta=vec2(off)+.13+.74*jitter-fract(p);
            closest=min(closest,dot(delta,delta));
        }
    return smoothstep(.015,.84,sqrt(closest));
}

vec4 cloudColumn(vec2 uv) {
                                                                                             
                                                               
    float region = fbm(uv, 3, 10, 2);
    float big = smoothstep(0.36, 0.67, fbm(uv, 5, 40, 2));
    // Warp the coverage once at bake time. The same periodic field shapes
    // the cloud silhouette, its distant approximation and its shadow.
    vec2 flow = vec2(fbm(uv, 17, 100, 2), fbm(uv, 17, 110, 2));
    vec2 bank = uv + .026 * (flow - .5);
    float n = mix(fbm(bank, 22, 20, 4), fbm(bank, 9, 30, 4), big);
    // Sculpt broken, wind-stretched edges once. The march and shadow
    // lookup reuse the same field, including along the texture seam.
    vec2 curl = vec2(fbm(bank,31,124,3),fbm(bank,39,129,3));
    vec2 torn = uv + .011*(curl-.5);
    n += .096*(fbm(torn,52,120,3)-.5);
    float open = smoothstep(0.30, 0.66, region);
    float threshold = mix(0.68, 0.45, open);
    float coverage = clamp((n - threshold) / mix(0.20, 0.26, big), 0.0, 1.0);
    // Only the broad parts of a bank can rise into tall towers.
    // Small curls near the rim fall away into low wisps.
    float bulk=mix(fbm(uv,22,20,2),fbm(uv,9,30,2),big);
    float body=smoothstep(threshold-.05,threshold+.22,bulk);
    float height=mix(.31,1.,big)*mix(.79,1.,open)*mix(.42,1.,body);
    float dark = smoothstep(0.44, 0.72, fbm(uv, 8, 50, 3)) * mix(0.24, 0.85, big);
    // Warp the small-scale erosion field before baking it. Both inputs
    // wrap across the texture edges, including when a front crosses a seam.
    vec2 eddy = vec2(fbm(uv, 4, 80, 3), fbm(uv, 4, 90, 3));
    float detail = fbm(uv + .081 * (eddy - .5), 7, 70, 5);
    vec2 d=uv+.064*(eddy-.5)+.012*(curl-.5);
    float ribs=mix(billow(d,9,140),billow(d,21,142),.36);
    detail=clamp(.5+.94*(detail-.5)+.39*(ribs-.5)+.12*(curl.y-.5),0.,1.);
    return vec4(coverage,dark,height,detail);
}

void main() {
    oCoverage=cloudColumn(vNdc*.5+.5);
}
