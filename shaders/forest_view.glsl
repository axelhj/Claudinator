// A filtered crown height and its analytic gradient in local XZ. Reuse
// four lattice values for both colour and slope without texture fetches.
vec3 reliefNoise(GroundGrid grid, vec2 offset) {
    vec2 p=grid.uv+offset;
    ivec2 c=grid.origin+ivec2(floor(p));
    float a=terrainHash(c), b=terrainHash(c+ivec2(1,0));
    float d=terrainHash(c+ivec2(0,1)), e=terrainHash(c+ivec2(1));
    vec2 f=fract(p), t=f*f*(3.-2.*f);
    vec2 slope=6.*f*(1.-f)*vec2(mix(b-a,e-d,t.y),mix(d-a,e-b,t.x));
    float h=mix(mix(a,b,t.x),mix(d,e,t.x),t.y);
    return vec3(slope,h-.5);
}

vec3 reliefNoise(vec2 p) { return reliefNoise(GroundGrid(ivec2(0),p),vec2(0)); }

// The density channel is the probability of a tree in each 8 m planting
// square. Approximate the fraction of unoccluded ground by the probability
// that no projected crown intersects the ray. Limit the path at grazing
// angles so isolated stands retain gaps, even on a ridge.
void forestView(inout TerrainSurface t, vec3 pos, vec3 normal, float density,
                float mask, float handoff, float pooled, float crowns,
                float stand, float cluster, float span, float belt, float paving) {
    vec3 view = normalize(uCameraPos - pos);
    float down = clamp(dot(normal, view), 0., 1.);
    // Once a pixel spans many planting squares, density has already
    // been averaged over the patch. A second threshold would remove
    // most open woodland when looking down from a plane. Retain the
    // low-frequency variation without drawing subpixel trees.
    bool distant = (uDebugOff & kNoDistantForest)==0u;
    float broad = distant ? handoff*smoothstep(5.,34.,span) : 0.;
    float standTone = .52*crowns + .48*belt;
    float margin = mix(mix(.12,.48,down),.19,broad);
    mask *= smoothstep(.08,margin,density);
    if (distant) {
        mask *= 1.-handoff*smoothstep(.09,.64,paving);
        stand = mix(stand,standTone,broad);
        density += 1.15*broad*(standTone-.5)*density*(1.-density);
    }
    vec3 relief = vec3(0.);
    if (span<5.) relief=reliefNoise(groundGrid(pos.xz,ivec2(10,0),43),vec2(crowns,cluster)*(5./4.3))
                      *(1.-smoothstep(.8,5.,span));
    // Merge individual crowns into sun-facing groups before fading
    // their gradient. The 27 m features stay fixed through LOD changes
    // and render-origin shifts, including on oblique hillside views.
    if (distant && span>1. && span<24. && handoff>0.) {
        float groups = smoothstep(1.,4.,span)*(1.-smoothstep(7.,24.,span));
        relief += reliefNoise(groundGrid(pos.xz,ivec2(1,0),27),vec2(0))*(.46*handoff*groups);
    }
    // Keep a layer of overlapping crowns behind the isolated skyline
    // silhouettes. Follow the projected footprint across a mountainside,
    // blurring out the 8 m planting scale before the wider groves.
    float woods = distant ? handoff*smoothstep(.12,.67,density) : 0.;
    if (woods>0. && span<13.) {
        GroundGrid spot=groundGrid(pos.xz,ivec2(1,0),8);
        vec3 layer=reliefNoise(spot,vec2(cluster,standTone));
        float resolved=1.-smoothstep(3.,13.,span);
        relief+=layer*(.75*resolved*woods);
    }
    float path = inversesqrt(.055 + .945*down*down);
    // Coarse estimate of the generator's lowland and upland pine fractions.
    // Reuse the terrain's filtered 70 m stand noise and the two crown scales.
    float pine = clamp(.14 + .55*smoothstep(60.,120.,pos.y)
                     + .24*smoothstep(100.,260.,pos.y) + .64*(stand-.5), .04, .94);
    float age = uPineTone.w;
    float deciduous = mix(.38,1.,smoothstep(.71,1.,uForestTone.a));
    float size = mix(deciduous, .85, pine) * age;
    float depth = density * size * (.84 + .32*cluster + .82*relief.z + .16*broad);
    float ground = exp2(-(1.55+.90*woods) * depth * path);
    float cover = mask * (1.-ground) * handoff;

    // Ground receives shadows even through gaps. Fade these in as projected
    // individual shadows retire. Crown self-shading only affects proxy leaves.
    float shades = (uDebugOff & 32u)==0u ? (1. - .30*uWeather.z)*(1. - .25*uWeather.x) : 0.;
    float groundShade = shades * mask * pooled * (1.-exp2(-1.65*depth));
    // At low elevations shaded sides of trees obscure sunlit gaps.
    float sides = (1.-smoothstep(.20,.75,down))*(1.-smoothstep(.35,.8,density));
    groundShade += (1.-groundShade)*sides*.29*min(1.,age)*mask*pooled*shades;
    float canopyShade = shades * (.38-.28*crowns+.13*density+.08*sides);
    vec3 oak = vec3(.115,.185,.034)*uForestTone.rgb;
    if (uForestTone.r>1.6) {
        float late=smoothstep(.21,.79,.64*cluster+.36*stand);
        oak*=mix(vec3(1.14,1.47,.84),vec3(.68,.62,.81),late);
    }
    vec3 conifer = vec3(.051,.117,.052)*uPineTone.rgb;
    vec3 leaves = mix(oak,conifer,pine);
    if (uWeather.x > .001) {
        float boughs = mix(.29, .59, pine) + .15 * down;
        leaves = mix(leaves, vec3(.53,.57,.60), uWeather.x * boughs);
    }
    leaves *= max(.23,.47+.96*crowns+1.14*relief.z+.17*smoothstep(.55,1.,down)) * (1.-canopyShade);
    // Transfer the wider individual shadows to pooled ground shade and
    // darken the proxy crowns too, including when draw distance contracts.
    float closure = smoothstep(.10,.82,density*min(1.1,sqrt(age)));
    float loss = mix(.12+.33*closure,.245+.045*closure,1.-smoothstep(.2,.62,down));
    vec3 shelter = 1.-shades*pooled*mask*loss*vec3(1.,.98,1.18);
    t.albedo = mix(t.albedo * (1.-.48*groundShade), leaves, cover)*shelter;
    t.occlusion *= 1.-mix(.18*groundShade,.42*canopyShade,cover);
    t.roughness = mix(t.roughness,.96,cover);

    // Tilt the proxy normal at crown scale. Fade relief as the pixel
    // footprint grows beyond individual crowns, retaining the hillside slope.
    vec3 bump = normalize(normal - vec3(relief.x,0.,relief.y)*.72);
    t.n = normalize(mix(t.n,bump,cover));
}
