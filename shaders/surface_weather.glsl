#include "rain_rings.glsl"

// Estimate snow caught on boughs from the directional shading already
// baked into the atlas. Do not recolour the silhouette or the bare trunk.
vec3 frostedCrown(vec3 colour, vec3 baked) {
    float exposure = smoothstep(.025, .24, luma(baked));
    float height = (vWindowId & 1u) != 0u ? 1. : smoothstep(.14, .74, vUv.y);
    float snow = uWeather.x * exposure * (.21 + .58 * height);
    return mix(colour, vec3(.52,.56,.58) * (.41 + .75 * exposure), snow);
}

void surfaceWeather(vec3 up, inout vec3 base, inout float roughness, inout float metallic, inout vec3 n) {
    float snow = uWeather.x;
    float rain = uWeather.y;
    if (max(snow, rain) < .001 || uSkinBase >= 0 || vWindowId == 0x7FFFE130u) return;
    if (uMoving || uParkedCar) {
        if (vMaterial == kCarPaintMaterial) roughness = mix(roughness, .145, rain);
        return;
    }
    if (vMaterial == kGroundMaterial) {
        // Terrain already receives snow before the distant forest layer.
        float wet = rain * (1. - .82 * snow);
        base *= 1. - .24 * wet;
        roughness = mix(roughness, .47, wet);
        return;
    }
    if (vMaterial == kLeavesMaterial || vMaterial == 17u) {
        if (snow > 0.) {
            bool tuft = vMaterial == kLeavesMaterial && (vWindowId & 15u) == 11u;
            float hold = smoothstep(-.16, .86, up.y);
            float light = clamp(.36 + 2.3 * luma(base), .45, 1.);
            float deposit = tuft ? .83 : vMaterial == 17u ? .49 * hold : .08 + .69 * hold;
            base = mix(base, vec3(.55,.59,.61) * light, snow * deposit);
        }
        base *= 1. - .16 * rain;
        return;
    }
    bool road = vMaterial == kAsphaltMaterial || vMaterial == kDirtTrackMaterial;
    bool paving = vMaterial == kPavingMaterial || vMaterial == kKerbMaterial || vMaterial == kConcreteLayer;
    bool field = vMaterial == kCropMaterial;
    bool hedge = vMaterial == 14u;
    bool roof = vMaterial >= 3u && vMaterial <= 9u;
    if (!(road || paving || field || hedge || roof || vMaterial == kRockLayer || vMaterial == kSandLayer)) return;

    vec2 world = vWorldPos.xz + uRenderOrigin;
    float footprint = max(length(dFdx(vWorldPos)), length(dFdy(vWorldPos)));
    float levelness = smoothstep(.27, .84, up.y);
    float wet = rain * (.35 + .65 * levelness);
    if (wet > 0.) {
        base *= 1. - (road ? .43 : .23) * wet;
        roughness = mix(roughness, road ? .27 : .39, wet);
        if ((road || paving) && up.y > .84) {
            float pool = smoothstep(.48, .72, terrainNoise(world * .49, footprint * .49));
            pool *= wet * smoothstep(.86, .998, up.y);
            vec2 ring = rainSlope(world, footprint, uCloudTime);
            n = normalize(mix(n, up + vec3(ring.x,0.,ring.y) * .12, .86 * pool));
            roughness = mix(roughness, .115, pool);
            base *= 1. - .29 * pool;
        }
    }
    if (snow <= .001 || (levelness <= 0. && !field)) return;
    float clump = terrainNoise(world * .87, footprint * .87);
    float powder = levelness * (.84 + .16 * clump);
    if (road) {
        // Use the surface's existing across-lane coordinates for compacted
        // tracks. Junctions have no single direction and stay churned up.
        float grit = terrainNoise(world * 5., footprint * 5.);
        float slush = .11 + .26 * clump + .16 * grit;
        if (vMaterial == kAsphaltMaterial && vUv.x < kJunctionUv - 200.) {
            float lane = floor(vUv.x / kLane);
            float drift = roadNoise(vec2(lane, vUv.y / 11.), 32u) - .5;
            float across = abs(vUv.x - (lane + .5) * kLane + .34 * drift);
            float track = abs(across - .81 + .09 * (clump - .5) + .06 * (grit - .5));
            float band = 1. - smoothstep(.08,.27 + .09 * grit,track);
            float traffic = 1. - smoothstep(.10,.74,footprint);
            // Slush builds up at the edges of a lane. Offset the two passes
            // together and let the powder show through in broken patches.
            float churn = .38 * (1. - smoothstep(.5,1.66,across));
            float furrow = band * (.32 + .38 * grit + .12 * drift);
            slush *= 1. - traffic * (churn + (1.-churn) * furrow);
        }
        powder *= slush;
    } else if (paving) powder *= .48 + .42 * clump;
    else if (field) powder = .81 + .16 * clump;
    else if (hedge) powder *= .8;
    else if (vMaterial == 5u) powder *= .54; // keep painted lines legible
    float settled = snow * powder;
    float tone = .88 + .14 * clump + .09 * (luma(base) - .2);
    base = mix(base, vec3(.70,.76,.80) * tone, settled);
    metallic *= 1. - settled;
    roughness = mix(roughness, road ? .57 : .88, settled);
    n = normalize(mix(n, up, .68 * settled));
}
