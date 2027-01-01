#include "rain_rings.glsl"

// Estimate snow caught on boughs from the directional shading already
// baked into the atlas. Do not recolour the silhouette or the bare trunk.
vec3 frostedCrown(vec3 colour, vec3 baked,uint id) {
    float exposure = smoothstep(.025, .24, luma(baked));
    float height = (id & 1u) != 0u ? 1. : smoothstep(.14, .74, vUv.y);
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
    bool ground = vMaterial == kGroundMaterial;
    bool field = vMaterial == kCropMaterial;
    if (ground && rain < .001) return;
    // Keep rainfall and slush locked to centimetres even several
    // thousand kilometres from the starting square.
    vec2 local = vWorldPos.xz;
    float footprint = max(length(dFdx(vWorldPos)), length(dFdy(vWorldPos)));
    if ((ground || field) && rain > .001) {
        // Water films collect in hollows between much rougher tufts. Keep
        // their pattern fixed across field boundaries and terrain LODs.
        float wet = rain * (1. - .82 * snow);
        float hollow = groundNoise(local,ivec2(4,3),85,vec2(0),footprint / 17.);
        float clods = groundNoise(local,ivec2(5,0),17,vec2(0),footprint / 3.4);
        float tufts = groundNoise(local,ivec2(68,51),50,vec2(0),footprint * 1.7);
        float film = smoothstep(.44,.71,.39*hollow + .38*clods + .23*tufts);
        film *= smoothstep(.74,.99,up.y);
        // Keep variation in the underlying material. Distant fields lose
        // their normal detail, so unresolved glints become a diffuse lobe.
        float damp = mix(.77,.42,film) + .17*(roughness-.7);
        base *= 1. - wet * (.17 + .14 * film);
        roughness = mix(roughness, clamp(damp,.38,.9), wet);
        vec2 slope = .28 * vec2(clods-tufts, hollow+tufts-1.);
        n = normalize(n + vec3(slope.x,0.,slope.y) * wet);
    }
    if (ground) return;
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
    bool hedge = vMaterial == 14u;
    bool roof = vMaterial >= 3u && vMaterial <= 9u;
    if (!(road || paving || field || hedge || roof || vMaterial == kRockLayer || vMaterial == kSandLayer)) return;

    float levelness = smoothstep(.27, .84, up.y);
    float wet = rain * (.35 + .65 * levelness);
    if (wet > 0. && !field) {
        vec2 plane = local + vec2(.63,-.78) * vWorldPos.y;
        float patchiness = groundNoise(plane,ivec2(49,0),100,vec2(0),footprint * .49);
        float grit = groundNoise(plane,ivec2(18,0),5,vec2(0),footprint * 3.6);
        float film = .67 * patchiness + .33 * grit;
        if (vMaterial == kAsphaltMaterial && vUv.x < kJunctionUv - 200.) {
            float across = abs(fract(abs(vUv.x)/kLane) - .5) * kLane;
            float rut = 1. - smoothstep(.08,.38,abs(across-.85));
            film += .10 * rut * (1.-smoothstep(.07,.38,footprint));
        }
        base *= 1. - ((road ? .35 : .16) + .14 * film) * wet;
        float damp = (road ? .39 : .49) + .40 * (.5 - film);
        roughness = mix(roughness, damp, wet);
        if ((road || paving) && up.y > .84) {
            float pool = smoothstep(.55, .72, film);
            pool *= wet * smoothstep(.86, .998, up.y);
            vec2 ring = rainSlope(ivec2(uRenderOrigin),local,footprint,uCloudTime);
            n = normalize(mix(n, up + vec3(ring.x,0.,ring.y) * .18, .94 * pool));
            roughness = mix(roughness, .115, pool);
            base *= 1. - .29 * pool;
        }
    }
    if (snow <= .001 || (levelness <= 0. && !field)) return;
    float clump = groundNoise(local,ivec2(87,0),100,vec2(0),footprint * .87);
    float powder = levelness * (.84 + .16 * clump);
    if (road) {
        float grit = groundNoise(local,ivec2(5,0),1,vec2(0),footprint * 5.);
        float slush = .11 + .26 * clump + .16 * grit;
        if (vMaterial == kAsphaltMaterial && vUv.x < kJunctionUv - 200.) {
            float lane = floor(vUv.x / kLane);
            float drift = roadNoise(vec2(lane, vUv.y / 11.), 32u) - .5;
            float across = abs(vUv.x - (lane + .5) * kLane + .34 * drift);
            float track = abs(across - .81 + .09 * (clump - .5) + .06 * (grit - .5));
            float band = 1. - smoothstep(.08,.27 + .09 * grit,track);
            float traffic = 1. - smoothstep(.10,.74,footprint);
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
