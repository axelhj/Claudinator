// Terrain surface for Material::Ground (src/gen/terrain_mesh.hpp): grass, dune grass, dry and
// wet sand, and rock, blended per pixel from the height above the sea, the slope and
// world-fixed noise, so the beach costs no geometry. Rock is projected three ways (cliffs
// would stretch a top-down projection). Included by pbr.frag after uAlbedo, uDetail and
// cotangentFrame.

const uint kGroundMaterial = 0u, kConcreteLayer = 2u, kSandLayer = 11u, kRockLayer = 12u;  // src/material_id.hpp

uniform vec2 uRenderOrigin;  // world xz of the render-space origin (noise must not move)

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

vec3 tangentNormal(vec4 detail) {
    vec3 t = vec3(detail.xy * 2.0 - 1.0, 0.0);
    t.z = sqrt(max(1.0 - dot(t.xy, t.xy), 0.0));
    return t;
}

// fineSlope: 1 - normal.y measured 4 m across (from the mesh, see src/gen/terrain_mesh.hpp);
// paved: 1 on downtown ground (src/gen/city_ground.hpp), concrete slabs there.
TerrainSurface terrainSurface(vec3 pos, vec3 geomN, float fineSlope, float paved, vec3 tint) {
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
    rock = max(rock, 0.85 * smoothstep(250.0, 320.0, h + 80.0 * wobble));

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
        a = mix(a, a2, 0.5);
        a.rgb *= 0.8 + 0.4 * n4;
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
    if (paved > 0.0) {  // 4 m concrete slabs, each its own tone, darker joints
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
    t.albedo *= tint;
    return t;
}
