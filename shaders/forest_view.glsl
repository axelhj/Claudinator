// A filtered crown height and its analytic gradient in local XZ. Reuse
// four lattice values for both colour and slope without texture fetches.
vec3 crownRelief(vec2 world, float span) {
    if (span >= 5.) return vec3(0.);
    vec2 p = world / 4.3;
    ivec2 c = ivec2(floor(p));
    float a=terrainHash(c), b=terrainHash(c+ivec2(1,0));
    float d=terrainHash(c+ivec2(0,1)), e=terrainHash(c+ivec2(1));
    vec2 f=fract(p), t=f*f*(3.-2.*f);
    vec2 slope=6.*f*(1.-f)*vec2(mix(b-a,e-d,t.y),mix(d-a,e-b,t.x));
    float h=mix(mix(a,b,t.x),mix(d,e,t.x),t.y);
    return vec3(slope,h-.5)*(1.-smoothstep(.8,5.,span));
}

// The density channel is the probability of a tree in each 8 m planting
// square. Approximate the fraction of unoccluded ground by the probability
// that no projected crown intersects the ray. Limit the path at grazing
// angles so isolated stands retain gaps, even on a ridge.
void forestView(inout TerrainSurface t, vec3 pos, vec3 normal, float density,
                float mask, float handoff, float pooled, float crowns,
                float stand, float cluster, float span) {
    vec3 view = normalize(uCameraPos - pos);
    float down = clamp(dot(normal, view), 0., 1.);
    mask *= smoothstep(.08,mix(.12,.48,down),density);
    vec3 relief = crownRelief(pos.xz+uRenderOrigin+vec2(crowns,cluster)*5.,span);
    float path = inversesqrt(.055 + .945*down*down);
    // Coarse estimate of the generator's lowland and upland pine fractions.
    // Reuse the terrain's filtered 70 m stand noise and the two crown scales.
    float pine = clamp(.20 + .32*smoothstep(65.,130.,pos.y)
                     + .36*smoothstep(100.,600.,pos.y) + .64*(stand-.5), .04, .94);
    float age = uPineTone.w;
    float deciduous = mix(.38,1.,smoothstep(.71,1.,uForestTone.a));
    float size = mix(deciduous, .85, pine) * age;
    float depth = density * size * (.84 + .32*cluster + .82*relief.z);
    float ground = exp2(-1.55 * depth * path);
    float cover = mask * (1.-ground) * handoff;

    // Ground receives shadows even through gaps. Fade these in as projected
    // individual shadows retire. Crown self-shading only affects proxy leaves.
    float shades = (uDebugOff & 32u)==0u ? 1. : 0.;
    float groundShade = shades * mask * pooled * (1.-exp2(-1.65*depth));
    // At low elevations shaded sides of trees obscure sunlit gaps.
    float sides = (1.-smoothstep(.20,.75,down))*(1.-smoothstep(.35,.8,density));
    groundShade += (1.-groundShade)*sides*.29*min(1.,age)*mask*pooled*shades;
    float canopyShade = shades * (.38-.28*crowns+.13*density+.08*sides);
    vec3 oak = vec3(.115,.185,.034)*uForestTone.rgb;
    vec3 conifer = vec3(.051,.117,.052)*uPineTone.rgb;
    vec3 leaves = mix(oak,conifer,pine);
    leaves *= max(.23,.47+.96*crowns+1.14*relief.z+.17*smoothstep(.55,1.,down)) * (1.-canopyShade);
    t.albedo = mix(t.albedo * (1.-.48*groundShade), leaves, cover);
    t.occlusion *= 1.-mix(.18*groundShade,.42*canopyShade,cover);
    t.roughness = mix(t.roughness,.96,cover);

    // Tilt the proxy normal at crown scale. Fade relief as the pixel
    // footprint grows beyond individual crowns, retaining the hillside slope.
    vec3 bump = normalize(normal - vec3(relief.x,0.,relief.y)*.72);
    t.n = normalize(mix(t.n,bump,cover));
}
