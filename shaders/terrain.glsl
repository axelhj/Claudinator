// Terrain surface for Material::Ground (src/gen/terrain_mesh.hpp): grass, dune grass, dry and
// wet sand, and rock, blended per pixel from the height above the sea, the slope and
// world-fixed noise, so the beach costs no geometry. Rock is projected three ways (cliffs
// would stretch a top-down projection). Included by pbr.frag after uAlbedo, uDetail and
// cotangentFrame.

const uint kGroundMaterial = 0u, kConcreteLayer = 2u, kSandLayer = 11u, kRockLayer = 12u;  // src/material_id.hpp

uniform vec2 uRenderOrigin;  // world xz of the render-space origin (noise must not move)
layout(binding = 13) uniform sampler2DArray uParkAtlas;
layout(std430, binding = 2) readonly buffer ParkAtlasBounds { vec4 uParkAtlasBounds[]; };
uniform int uParkAtlasLayers;

vec3 metroCover(vec2 world, vec2 dx, vec2 dy) {
    vec3 cover = vec3(0.0);
    for (int layer = 0; layer < uParkAtlasLayers; ++layer) {
        vec4 bounds = uParkAtlasBounds[layer];
        vec2 uv = (world - bounds.xy) * bounds.z;
        if (all(greaterThan(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0))))
            cover = max(cover, vec3(textureGrad(uParkAtlas, vec3(uv, float(layer)), dx * bounds.z, dy * bounds.z).rg, 1.0));
    }
    return cover;
}

struct TerrainSurface {
    vec3 albedo;
    float roughness;
    float occlusion;
    vec3 n;
};

float terrainHash(ivec2 c) {
    uint h = uint(c.x) * 0x8da6b343u ^ uint(c.y) * 0xd8163841u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return float(h) / 4294967296.0;
}

// Smooth value noise in [0, 1), lattice spacing 1.
float terrainNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    ivec2 c = ivec2(i);
    float a = terrainHash(c), b = terrainHash(c + ivec2(1, 0));
    float d = terrainHash(c + ivec2(0, 1)), e = terrainHash(c + ivec2(1, 1));
    return mix(mix(a, b, f.x), mix(d, e, f.x), f.y);
}

float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

// Ground tone at a distance, about [-1, 1]: octaves of world noise (0.8 to 25 m), each faded
// out as the pixel's footprint fp nears its scale (no shimmer), the rest scaled up to keep the
// total contrast, so the ground stays mottled where the 2 m texture has averaged out.
// n: the noise at 0.8, 2.3, 5.3, 9 and 25 m.
float groundMottle(float fp, float n[5]) {
    const float scale[5] = float[5](0.8, 2.3, 5.3, 9.0, 25.0), amp[5] = float[5](0.5, 0.6, 0.7, 0.8, 0.6);
    float sum = 0.0, kept = 0.0, full = 0.0;
    for (int i = 0; i < 5; ++i) {
        float a = amp[i] * (1.0 - smoothstep(scale[i] * 0.15, scale[i] * 0.45, fp));
        float clump = i < 3 ? smoothstep(0.25, 0.75, n[i]) : n[i];  // the small ones sharper: tufts
        sum += a * (clump - 0.5), kept += a * a, full += amp[i] * amp[i];
    }
    return sum * min(sqrt(full / max(kept, 1e-3)), 2.5) * 2.5;
}

vec3 tangentNormal(vec4 detail) {
    vec3 t = vec3(detail.xy * 2.0 - 1.0, 0.0);
    t.z = sqrt(max(1.0 - dot(t.xy, t.xy), 0.0));
    return t;
}

float treeCanopyBlend(float distanceToCamera) {
    return smoothstep(3250.0, 4200.0, distanceToCamera);  // gen::kTreeCanopyEnd
}

// Cell terrain: uv.x measures fine-scale slope; uv.y is positive paving or negative canopy.
// Far terrain: uv.x is filtered canopy cover; uv.y is local paving or negative regional hardscape.
TerrainSurface terrainSurface(vec3 pos, vec3 geomN, vec2 ground, vec3 tint, int farLayer) {
    bool farTile = farLayer > 0;
    float fineSlope = farTile ? 0.0 : ground.x;
    float paved = farTile ? ground.y : max(ground.y, 0.0);
    float forest = farTile ? ground.x : max(-ground.y, 0.0);
    vec2 world = pos.xz + uRenderOrigin;
    // Each noise is turned to its own angle: value-noise contours hug the lattice axes, and
    // borders drawn along them (rock, sand) would wind in axis-aligned loops.
    const mat2 r1 = mat2(0.8, 0.6, -0.6, 0.8), r2 = mat2(0.28, 0.96, -0.96, 0.28);
    const mat2 r3 = mat2(0.6, -0.8, 0.8, 0.6), r4 = mat2(-0.96, 0.28, -0.28, -0.96);
    float n1 = terrainNoise(r1 * world / 9.0), n2 = terrainNoise(r2 * world / 2.3);
    float n3 = terrainNoise(r3 * world / 70.0);
    float wobble = 0.65 * n1 + 0.35 * n2 - 0.5;  // about [-0.5, 0.5]
    float h = pos.y, slope = max(1.0 - geomN.y, fineSlope);

    // Dry sand up to a wavy line ~2 m above the sea, then a dune band where grass tufts thin
    // out towards the beach; wet sand at the waterline.
    float sandTop = 2.0 + 1.2 * wobble + 0.8 * (n3 - 0.5);
    float sand = 1.0 - smoothstep(sandTop - 0.25, sandTop + 0.25, h);
    float dune = 1.0 - smoothstep(sandTop, sandTop + 1.8, h);
    float tufts = smoothstep(0.4, 0.6, terrainNoise(r3 * world / 0.8) + 0.4 * (n2 - 0.5));
    sand = max(sand, dune * (1.0 - tufts));
    float wet = 1.0 - smoothstep(0.2, 0.7, h + 0.3 * wobble);
    // Rock on steep ground (cliff risers, rocky coast) and on the high peaks. The slope
    // threshold wanders with ~25 m noise: on coarse LODs the slope hint is interpolated
    // linearly over 16-32 m triangles, and a fixed threshold would cut rock patches along them.
    float n4 = terrainNoise(r4 * world / 25.0 + 17.0);
    float threshold = 0.33 + 0.26 * (n4 - 0.5) + 0.12 * wobble;
    float rock = smoothstep(threshold - 0.05, threshold + 0.05, slope);
    float exposed = smoothstep(480.0, 1050.0, h + 140.0 * (n3 - 0.5));
    rock = max(rock, 0.62 * exposed * smoothstep(0.035, 0.25, slope));
    // Above the alpine grass limit even the gentler faces are scree or bedrock.
    rock = max(rock, smoothstep(980.0, 1310.0, h));
    // Outcrops end in a crisp, broken edge against the grass (a soft blend read as a stain).
    float edgeN = terrainNoise(r1 * world / 1.3 + 9.0) - 0.5;
    rock = smoothstep(0.38, 0.62, rock + 0.5 * edgeN * (1.0 - smoothstep(0.1, 0.5, length(dFdx(world)) + length(dFdy(world)))));

    // Top-down layers; the render origin is a whole number of cells, so pos.xz tiles like world.
    vec2 uv = pos.xz / kMaterialTile;
    mat3 frame = cotangentFrame(geomN, pos, pos.xz);
    vec4 gA = texture(uAlbedo, vec3(uv, 0.0)), gD = texture(uDetail, vec3(uv, 0.0));
    vec4 sA = texture(uAlbedo, vec3(uv, float(kSandLayer)));
    vec4 sD = texture(uDetail, vec3(uv, float(kSandLayer)));
    // Grass: large dry / lush patches, a little yellower in the dunes.
    vec3 grass = gA.rgb * mix(vec3(0.85, 1.0, 0.8), vec3(1.35, 1.2, 0.75), n3 * 0.8 + 0.2 * dune);
    vec3 sandC = sA.rgb * mix(1.0, 0.55, wet);
    float sandR = mix(sA.a, 0.35, wet);

    // At a distance (fp: metres per pixel, the footprint's area, so seen at a slant it keeps
    // detail across) the 2 m texture averages to flat colour; detail at larger scales takes
    // over: the grass texture again at 7.1 m and 23 m (clumps and tussocks), turned, each as
    // much as the scale below it has faded, and the mottle, stronger the more has faded. Dry
    // patches over tens of metres, and worn bare earth in some.
    vec2 dx = dFdx(world), dy = dFdy(world);
    vec2 pixelSpan = vec2(length(dx), length(dy));
    vec3 metro = uParkAtlasLayers > 0 ? metroCover(world, dx, dy) : vec3(0.0);
    float park = metro.x;
    if (farLayer > 1 && metro.z > 0.0)
        paved = -metro.y * smoothstep(2.0, 12.0, h) * smoothstep(0.93, 0.99, geomN.y);
    float fp = max(sqrt(pixelSpan.x * pixelSpan.y), 1e-4);
    float faded = smoothstep(0.01, 0.12, fp), faded7 = smoothstep(0.05, 0.4, fp);
    float n0 = terrainNoise(r2 * world / 0.8 + 31.0), n5 = terrainNoise(r4 * world / 5.3 + 5.0);
    float m = groundMottle(fp, float[5](n0, n2, n5, n1, n4));
    const mat2 turn7 = mat2(0.96, -0.28, 0.28, 0.96), turn23 = mat2(0.42, 0.91, -0.91, 0.42);
    float mean = max(luma(textureLod(uAlbedo, vec3(uv, 0.0), 12.0).rgb), 1e-3);
    float c7 = luma(texture(uAlbedo, vec3(turn7 * world / 7.1, 0.0)).rgb) / mean;
    float c23 = luma(texture(uAlbedo, vec3(turn23 * world / 23.0, 0.0)).rgb) / mean;
    grass *= pow(c7, 3.0 * faded) * pow(c23, 3.0 * faded7);  // the texture's own contrast is low
    grass *= 1.0 + m * (0.08 + 0.1 * faded);
    // Grass in warm worn patches and greener hollows. The small-scale noise
    // moves the boundaries, then filters out as its footprint runs subpixel.
    float tussock = mix(n5, 0.5, smoothstep(0.8, 2.4, fp));
    float moisture = 0.53 * n4 + 0.28 * n1 + 0.19 * tussock;
    float dry = smoothstep(0.45, 0.74, moisture);
    float lush = 1.0 - smoothstep(0.29, 0.55, moisture);
    grass *= mix(vec3(1.0), vec3(0.83, 1.16, 0.85), lush);
    grass = mix(grass, luma(grass) * vec3(1.31, 1.06, 0.58), 0.63 * dry);
    // Land-cover colour survives after the individual tussocks and tufts fade.
    float span = max(pixelSpan.x, pixelSpan.y);
    float belt = terrainNoise(r2 * world / 1100.0 + 15.0);
    float meadowPatch = terrainNoise(r1 * world / 290.0 + vec2(belt, -belt) * 1.7);
    belt = mix(belt, 0.5, smoothstep(260.0, 780.0, span));
    meadowPatch = mix(meadowPatch, 0.5, smoothstep(65.0, 220.0, span));
    float cover = smoothstep(0.24, 0.78, 0.54 * belt + 0.36 * meadowPatch + 0.10 * n3);
    float inland = smoothstep(3.0, 27.0, h);
    vec3 hillGrass = mix(vec3(0.56, 0.83, 0.71), vec3(1.56, 1.23, 0.69), cover);
    grass *= mix(vec3(1.0), hillGrass, inland * (1.0 - 0.76 * abs(paved)));
    // The vertex tint for heath, crop colour and bank sediment is the grass's: not the bare earth,
    // sand or rock.
    grass *= tint;
    // Greens and darker woodland masses remain readable after individual
    // trees have fallen below the pixel footprint.
    vec3 parkTone = mix(vec3(0.58, 1.23, 0.60), vec3(0.36, 0.71, 0.43), meadowPatch);
    grass *= mix(vec3(1.0), parkTone, park);
    // At aerial scale the canopy absorbs light and keeps the park legible
    // against neighbourhood hardscape even after the ground texture filters out.
    vec3 aerialPark = mix(vec3(0.046, 0.117, 0.033), vec3(0.024, 0.065, 0.028), meadowPatch);
    grass = mix(grass, aerialPark, park * smoothstep(5.0, 40.0, span));
    float bare = smoothstep(0.69, 0.74, 0.4 * n1 + 0.3 * n5 + 0.15 * n2 + 0.15 * n0) * smoothstep(0.45, 0.65, n3) * (1.0 - dune);
    vec3 earth = luma(sA.rgb) * vec3(0.42, 0.34, 0.22) * (0.8 + 0.4 * n0) * mix(1.0, c7, 0.5 * faded);
    grass = mix(grass, earth, bare);
    sandC *= 1.0 + m * (0.05 + 0.06 * faded);

    // Scree: grey gravel fans on the slopes just below the rock, grass tufts through it.
    float scree = smoothstep(threshold - 0.16, threshold - 0.04, slope) * (1.0 - sand);
    scree *= smoothstep(0.45, 0.65, 0.6 * n5 + 0.4 * n1);
    vec3 gravel = vec3(0.15, 0.145, 0.13) * (0.8 + 0.4 * mix(n0, 0.5, faded)) * (1.0 + 0.08 * m);
    grass = mix(grass, gravel, 0.85 * scree * (1.0 - 0.5 * tufts));

    TerrainSurface t;
    t.albedo = mix(grass, sandC, sand);
    t.roughness = mix(gA.a, sandR, sand);
    t.occlusion = mix(gD.b, sD.b, sand);
    t.n = normalize(frame * mix(tangentNormal(gD), tangentNormal(sD), sand));
    if (rock > 0.0) {
        vec3 w = pow(abs(geomN), vec3(4.0));
        w /= w.x + w.y + w.z;
        const float s = 1.0 / (3.0 * kMaterialTile);  // 6 m per repeat
        vec3 ux = vec3(pos.zy * s, float(kRockLayer)), uy = vec3(pos.xz * s, float(kRockLayer));
        vec3 uz = vec3(pos.xy * s, float(kRockLayer));
        vec4 a = w.x * texture(uAlbedo, ux) + w.y * texture(uAlbedo, uy) +
                 w.z * texture(uAlbedo, uz);
        // From a few hundred metres the 6 m repeat stacks into a dotted lattice: average with a
        // second sample at an unrelated scale (~23 m) and angle, and vary the tone with world
        // noise, so no period survives.
        const mat2 turn = mat2(0.8, 0.6, -0.6, 0.8);
        const float s2 = 1.0 / 23.3;
        vec4 a2 = w.x * texture(uAlbedo, vec3(turn * pos.zy * s2, float(kRockLayer))) +
                  w.y * texture(uAlbedo, vec3(turn * pos.xz * s2, float(kRockLayer))) +
                  w.z * texture(uAlbedo, vec3(turn * pos.xy * s2, float(kRockLayer)));
        // Multiplied (by the second's contrast) rather than averaged, so both keep their cracks.
        float rockMean = max(luma(textureLod(uAlbedo, vec3(0.5, 0.5, float(kRockLayer)), 12.0).rgb), 1e-3);
        a.rgb *= clamp(luma(a2.rgb) / rockMean, 0.4, 1.6);
        a.rgb *= (0.8 + 0.4 * n4) * mix(vec3(0.74, 0.82, 0.91), vec3(1.32, 1.03, 0.72), cover * inland);
        // Faces (steep, seen from the side) show strata a few metres thick, warped, and
        // gullies running down them; steeper is darker. Gentle rock (peaks) is rubble.
        float face = smoothstep(0.3, 0.7, slope);
        float strata = 0.6 * terrainNoise(vec2(h / 3.2 + 1.5 * wobble, 0.5)) + 0.4 * terrainNoise(vec2(h / 11.0 + n3, 7.5));
        vec2 down = normalize(geomN.xz + vec2(1e-5));
        float gully = terrainNoise(vec2(dot(world, vec2(-down.y, down.x)) / 3.5, h / 30.0) + 11.0);
        a.rgb *= mix(1.0, 0.7 + 0.5 * strata, face) * (1.0 - 0.35 * face * smoothstep(0.6, 0.8, gully));
        a.rgb *= mix(1.05, 0.72, smoothstep(0.35, 0.9, slope));
        a.rgb *= mix(1.0, 0.68, smoothstep(1100.0, 1700.0, h));
        float rubble = smoothstep(0.25, 0.75, n0);
        a.rgb *= mix(1.0, 0.75 + 0.5 * rubble, (1.0 - face) * (1.0 - faded));
        float lichen = smoothstep(0.55, 0.75, terrainNoise(r1 * world / 6.0 + 3.0));
        a.rgb = mix(a.rgb, a.rgb * vec3(0.85, 0.95, 0.7), 0.6 * lichen);
        a.rgb *= 1.0 + m * (0.06 + 0.08 * faded);
        vec4 dx = texture(uDetail, ux), dy = texture(uDetail, uy), dz = texture(uDetail, uz);
        vec2 tx = dx.xy * 2.0 - 1.0, ty = dy.xy * 2.0 - 1.0, tz = dz.xy * 2.0 - 1.0;
        vec3 rn = normalize(geomN + w.x * vec3(0.0, tx.y, tx.x) + w.y * vec3(ty.x, 0.0, ty.y) +
                            w.z * vec3(tz.x, tz.y, 0.0));
        float ao = w.x * dx.b + w.y * dy.b + w.z * dz.b;
        t.albedo = mix(t.albedo, a.rgb, rock);
        t.roughness = mix(t.roughness, a.a, rock);
        t.occlusion = mix(t.occlusion, ao, rock);
        t.n = normalize(mix(t.n, rn, rock));
    }
    if (paved < 0.0) {
        // At borough scale the ground blends roofs, paving and planted spaces into one tone.
        float urban = min(-paved, 1.0) * (1.0 - park) * (1.0 - sand) * (1.0 - rock);
        vec3 concreteUV = vec3(uv, float(kConcreteLayer));
        vec4 concrete = texture(uAlbedo, concreteUV);
        vec4 detail = texture(uDetail, concreteUV);
        vec3 city = concrete.rgb * (0.72 * mix(.9, 1.08, n3));
        t.albedo = mix(t.albedo, city, urban);
        t.roughness = mix(t.roughness, concrete.a, urban);
        t.occlusion = mix(t.occlusion, detail.b, urban);
        t.n = normalize(mix(t.n, frame * tangentNormal(detail), urban));
    } else if (paved > 0.0) {  // 4 m concrete slabs, each its own tone, darker joints
        float p = smoothstep(0.4, 0.6, paved + 0.2 * (n2 - 0.5));
        vec4 cA = texture(uAlbedo, vec3(uv, float(kConcreteLayer)));
        vec4 cD = texture(uDetail, vec3(uv, float(kConcreteLayer)));
        vec2 g = abs(fract(world / 4.0) - 0.5);
        float edge = max(g.x, g.y), fw = max(fwidth(edge), 1e-4);
        float joint = smoothstep(0.494 - fw, 0.494, edge) * (1.0 - smoothstep(0.0, 0.08, fw));
        float tone = 0.88 + 0.22 * terrainHash(ivec2(floor(world / 4.0)) + 7919);
        t.albedo = mix(t.albedo, cA.rgb * 0.72 * tone * (1.0 - 0.5 * joint), p);
        t.roughness = mix(t.roughness, cA.a, p);
        t.occlusion = mix(t.occlusion, cD.b, p);
        t.n = normalize(mix(t.n, frame * tangentNormal(cD), p));
    }
    // Keep snow on sheltered slopes and in broad gullies. Use the same
    // world-space bands on both terrain representations, above vegetation.
    if (h > 1150.0) {
        float shelter = 0.5 - 0.5 * dot(geomN.xz, vec2(0.55, -0.83));
        float rolls = terrainNoise(r3 * world / 240.0);
        float wind = terrainNoise(r4 * world / 650.0 + vec2(20.0, 6.0));
        float snowline = 1640.0 + 300.0 * (wind - shelter) + 115.0 * (rolls - 0.5);
        float steepness = 1.0 - geomN.y;
        float hold = 0.08 + 0.21 * shelter + 0.15 * rolls;
        float retain = 1.0 - smoothstep(hold, hold + 0.22, steepness);
        float snow = smoothstep(snowline - 160.0, snowline + 140.0, h) * retain;
        float ice = smoothstep(0.51, 0.73, rolls) * smoothstep(0.4, 0.67, shelter);
        ice *= 1.0 - smoothstep(0.07, 0.28, steepness);
        vec3 snowTone = vec3(0.73, 0.79, 0.83) * (0.90 + 0.19 * n3);
        vec3 iceTone = vec3(0.28, 0.44, 0.52) * (0.87 + 0.24 * rolls);
        t.albedo = mix(t.albedo, mix(snowTone, iceTone, ice), snow);
        t.roughness = mix(t.roughness, mix(0.80, 0.32, ice), snow);
        t.n = normalize(mix(t.n, geomN, snow * 0.85));
    }
    // Apply canopy above the rock and grass surfaces. Its fine variation filters
    // into the broad woodland coverage as the projected crowns get smaller.
    if (forest > 0.08 && sand < 1.0) {
        float weight = smoothstep(0.08, 0.62, forest) * (1.0 - sand);
        float handoff = farTile ? 1.0 : treeCanopyBlend(length(uCameraPos - pos));
        float crowns = mix(0.60 * n1 + 0.40 * n4, meadowPatch, smoothstep(2.0, 14.0, span));
        vec3 canopy = mix(vec3(0.009, 0.024, 0.013), vec3(0.030, 0.058, 0.027), crowns);
        t.albedo = mix(t.albedo, canopy, weight * handoff);
    }
    return t;
}
