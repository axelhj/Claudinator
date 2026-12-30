                                                                                              
                                                                                     
                                                                                          
                                                                                        
                  

const uint kGroundMaterial = 0u, kConcreteLayer = 2u, kSandLayer = 11u, kRockLayer = 12u;                        

layout(binding = 13) uniform sampler2DArray uParkAtlas;
layout(BUFFER_SET std430, binding = 2) readonly buffer ParkAtlasBounds { vec4 uParkAtlasBounds[]; };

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

                                                   
float terrainNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    ivec2 c = ivec2(i);
    float a = terrainHash(c), b = terrainHash(c + ivec2(1, 0));
    float d = terrainHash(c + ivec2(0, 1)), e = terrainHash(c + ivec2(1, 1));
    return mix(mix(a, b, f.x), mix(d, e, f.x), f.y);
}

float terrainNoise(vec2 p, float footprint) {
    if (footprint >= 1.0) return 0.5;
    return mix(terrainNoise(p), 0.5, smoothstep(0.25, 1.0, footprint));
}

float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

                                                                                             
                                                                                               
                                                                                      
                                             
float groundMottle(float fp, float n[5]) {
    const float scale[5] = float[5](0.8, 2.3, 5.3, 9.0, 25.0), amp[5] = float[5](0.5, 0.6, 0.7, 0.8, 0.6);
    float sum = 0.0, kept = 0.0, full = 0.0;
    for (int i = 0; i < 5; ++i) {
        float a = amp[i] * (1.0 - smoothstep(scale[i] * 0.15, scale[i] * 0.45, fp));
        float clump = i < 3 ? smoothstep(0.25, 0.75, n[i]) : n[i];                                  
        sum += a * (clump - 0.5), kept += a * a, full += amp[i] * amp[i];
    }
    return sum * min(sqrt(full / max(kept, 1e-3)), 2.5) * 2.5;
}

vec3 tangentNormal(vec4 detail) {
    vec3 t = vec3(detail.xy * 2.0 - 1.0, 0.0);
    t.z = sqrt(max(1.0 - dot(t.xy, t.xy), 0.0));
    return t;
}

#include "forest_view.glsl"
#include "forest_floor.glsl"
#include "mountain.glsl"

float treeCanopyBlend(float distanceToCamera) {
    return smoothstep(3250.0 * uDrawDistanceScale, 4200.0 * uDrawDistanceScale, distanceToCamera);
}

                                                                                            
                                                                                                   
TerrainSurface pavedSlab(vec2 world, vec2 uv, mat3 frame) {
    vec4 cA = texture(uAlbedo, vec3(uv, float(kConcreteLayer)));
    vec4 cD = texture(uDetail, vec3(uv, float(kConcreteLayer)));
    vec2 slabId = world / 2.4;
    vec2 g = abs(fract(slabId) - 0.5);
    float edge = max(g.x, g.y), fw = max(fwidth(edge), 1e-4);
    float joint = smoothstep(0.496 - fw, 0.496, edge) * (1.0 - smoothstep(0.0, 0.08, fw));
    float visible = 1. - smoothstep(.08,.38,max(fwidth(slabId.x),fwidth(slabId.y)));
    float tone = .88 + .10 * (terrainHash(ivec2(floor(slabId)) + 7919) - .5) * visible;
    TerrainSurface slab;
    slab.albedo = cA.rgb * 0.72 * tone * (1.0 - 0.5 * joint);
    if (uWeather.x > 0.) {
        float dust = uWeather.x * (.38 + .47 * terrainNoise(world * .87));
        slab.albedo = mix(slab.albedo, vec3(.57,.62,.65) * (1. - .18 * joint), dust);
    }
    slab.roughness = cA.a;
    slab.occlusion = cD.b;
    slab.n = normalize(frame * tangentNormal(cD));
    return slab;
}

#include "desert.glsl"

TerrainSurface terrainSurface(vec3 pos, vec3 geomN, vec2 ground, vec3 tint, int farLayer) {
    bool farTile = farLayer > 0;
    float fineSlope = farTile ? 0.0 : ground.x;
    float paved = farTile ? ground.y : max(ground.y, 0.0);
    float forest = farTile ? ground.x : max(-ground.y, 0.0);
    vec2 world = pos.xz + uRenderOrigin;
    if (!farTile && paved >= 0.71 && pos.y < 980.0)
        return pavedSlab(world, pos.xz / kMaterialTile, cotangentFrame(geomN, pos, pos.xz));
    float noiseSpan = max(length(dFdx(pos.xz)), length(dFdy(pos.xz)));
    if (tint.b<=.001 && tint.r>.95) return desertSurface(pos,geomN,world,noiseSpan,paved,tint.g);
    float heightSpan = max(abs(dFdx(pos.y)), abs(dFdy(pos.y)));
    if (((uDebugOff>>8u)&15u)==4u) {
        vec3 facet = normalize(cross(dFdx(pos),dFdy(pos)));
        if (dot(facet,geomN)<0.) facet=-facet;
        geomN = normalize(mix(geomN,facet,.58*(1.-smoothstep(90.,260.,length(uCameraPos-pos)))));
    }
                                                                                            
                                                                              
    const mat2 r1 = mat2(0.8, 0.6, -0.6, 0.8), r2 = mat2(0.28, 0.96, -0.96, 0.28);
    const mat2 r3 = mat2(0.6, -0.8, 0.8, 0.6), r4 = mat2(-0.96, 0.28, -0.28, -0.96);
    float n1 = terrainNoise(r1 * world / 9.0, noiseSpan / 9.0), n2 = terrainNoise(r2 * world / 2.3, noiseSpan / 2.3);
    float n3 = terrainNoise(r3 * world / 70.0, noiseSpan / 70.0);
    float wobble = 0.65 * n1 + 0.35 * n2 - 0.5;                      
    float h = pos.y, slope = max(1.0 - geomN.y, fineSlope);

                                                                                             
                                                        
    float sandTop = 2.0 + 1.2 * wobble + 0.8 * (n3 - 0.5);
    float sand = 1.0 - smoothstep(sandTop - 0.25, sandTop + 0.25, h);
    float dune = 1.0 - smoothstep(sandTop, sandTop + 1.8, h);
    float tufts = smoothstep(0.4, 0.6, terrainNoise(r3 * world / 0.8, noiseSpan / 0.8) + 0.4 * (n2 - 0.5));
    sand = max(sand, dune * (1.0 - tufts));
    float wet = 1.0 - smoothstep(0.2, 0.7, h + 0.3 * wobble);
                                                                                        
                                                                                        
                                                                                                
    float n4 = terrainNoise(r4 * world / 25.0 + 17.0, noiseSpan / 25.0);


    float mountain = smoothstep(90., 430., h);
    float threshold = mix(.33, .235, mountain) + mix(.22, .052, mountain) * (n4-.5) + .05*wobble;
    float transition = .055 + .085*mountain;
    float rock = smoothstep(threshold - transition, threshold + transition, slope);
    float exposed = smoothstep(480.0, 1050.0, h + 140.0 * (n3 - 0.5));
    rock = max(rock, 0.62 * exposed * smoothstep(0.035, 0.25, slope));
                                                                                
    rock = max(rock, smoothstep(980.0, 1310.0, h));
                                                                                             
    float edgeN = terrainNoise(r1 * world / 1.3 + 9.0, noiseSpan / 1.3) - 0.5;
    float upland = smoothstep(160.0, 640.0, h);
    float rockEdge = rock + 0.5 * edgeN * (1.0 - smoothstep(0.1, 0.5, noiseSpan));
    rock = mix(smoothstep(0.38, 0.62, rockEdge), smoothstep(0.04, 0.96, rockEdge), upland);

                                                                                                 
    vec2 uv = pos.xz / kMaterialTile;
    mat3 frame = cotangentFrame(geomN, pos, pos.xz);
    vec4 gA = texture(uAlbedo, vec3(uv, 0.0)), gD = texture(uDetail, vec3(uv, 0.0));
    vec4 sA = texture(uAlbedo, vec3(uv, float(kSandLayer)));
    vec4 sD = texture(uDetail, vec3(uv, float(kSandLayer)));
                                                                       
    vec3 grass = gA.rgb * mix(vec3(0.85, 1.0, 0.8), vec3(1.35, 1.2, 0.75), n3 * 0.8 + 0.2 * dune);
    vec3 sandC = sA.rgb * mix(1.0, 0.55, wet);
    float sandR = mix(sA.a, 0.35, wet);

                                                                                             
                                                                                            
                                                                                             
                                                                                             
                                                                
    vec2 dx = dFdx(world), dy = dFdy(world);
    vec2 pixelSpan = vec2(length(dx), length(dy));
    vec3 metro = uParkAtlasLayers > 0 ? metroCover(world, dx, dy) : vec3(0.0);
    float park = metro.x;
    if (farLayer > 1 && metro.z > 0.0)
        paved = -metro.y * smoothstep(2.0, 12.0, h) * smoothstep(0.93, 0.99, geomN.y);
    float fp = max(sqrt(pixelSpan.x * pixelSpan.y), 1e-4);
    float faded = smoothstep(0.01, 0.12, fp), faded7 = smoothstep(0.05, 0.4, fp);
    float n0 = terrainNoise(r2 * world / 0.8 + 31.0, noiseSpan / 0.8), n5 = terrainNoise(r4 * world / 5.3 + 5.0, noiseSpan / 5.3);
    float m = groundMottle(fp, float[5](n0, n2, n5, n1, n4));
    const mat2 turn7 = mat2(0.96, -0.28, 0.28, 0.96), turn23 = mat2(0.42, 0.91, -0.91, 0.42);
    float mean = max(luma(textureLod(uAlbedo, vec3(uv, 0.0), 12.0).rgb), 1e-3);
    vec2 warp = vec2(n3, n4) * 0.76;
    float c7 = luma(texture(uAlbedo, vec3(turn7 * world / 7.1 + warp, 0.0)).rgb) / mean;
    float c23 = luma(texture(uAlbedo, vec3(turn23 * world / 23.0 - warp.yx, 0.0)).rgb) / mean;
    // These bands share the same grass texture and several noise octaves.
    // Budget their contrast together so coincident troughs cannot turn black.
    float grassDetail = .40*faded*(c7-1.) + .22*faded7*(c23-1.);
    grassDetail += .075*m*(1.-.67*mountain);
    grass = mix(grass, luma(grass)*vec3(.92,1.05,.75), .32*mountain);
                                                                            
                                                                             
    float tussock = mix(n5, 0.5, smoothstep(0.8, 2.4, fp));
    float moisture = 0.53 * n4 + 0.28 * n1 + 0.19 * tussock;
    float dry = smoothstep(0.45, 0.74, moisture);
    float lush = 1.0 - smoothstep(0.29, 0.55, moisture);
    grass *= mix(vec3(1.0), vec3(0.83, 1.16, 0.85), lush);
    grass = mix(grass, luma(grass) * vec3(1.31, 1.06, 0.58), 0.44 * dry * (1.0 - park));
                                                                               
    float span = max(pixelSpan.x, pixelSpan.y);
    float belt = terrainNoise(r2 * world / 1100.0 + 15.0, noiseSpan / 1100.0);
    float meadowPatch = terrainNoise(r1 * world / 290.0 + vec2(belt, -belt) * 1.7, 2.0 * noiseSpan / 290.0);
    belt = mix(belt, 0.5, smoothstep(260.0, 780.0, span));
    meadowPatch = mix(meadowPatch, 0.5, smoothstep(65.0, 220.0, span));
    float cover = smoothstep(0.24, 0.78, 0.54 * belt + 0.36 * meadowPatch + 0.10 * n3);
    float inland = smoothstep(3.0, 27.0, h);
    vec3 hillGrass = mix(vec3(0.56, 0.83, 0.71), vec3(1.16, 1.07, 0.81), cover);
    hillGrass = mix(hillGrass, mix(vec3(0.82, 0.92, 0.79), vec3(1.08, 1.02, 0.84), cover), upland);
    grass *= mix(vec3(1.0), hillGrass, inland * (1.0 - 0.76 * abs(paved)));
                                                                                                   
                    
    grass *= tint;
                                                                         
                                                   
    vec3 parkTone = mix(vec3(0.58, 1.23, 0.60), vec3(0.36, 0.71, 0.43), meadowPatch);
    grass *= mix(vec3(1.0), parkTone, park);
                                                                          
                                                                                 
    vec3 aerialPark = mix(vec3(0.046, 0.117, 0.033), vec3(0.024, 0.065, 0.028), meadowPatch);
    grass = mix(grass, aerialPark, park * smoothstep(5.0, 40.0, span));
    float bare = (1.-.8*mountain) * smoothstep(0.69, 0.74, 0.4 * n1 + 0.3 * n5 + 0.15 * n2 + 0.15 * n0) * smoothstep(0.45, 0.65, n3) * (1.0 - dune);
    vec3 earth = luma(sA.rgb) * vec3(0.42, 0.34, 0.22) * (0.8 + 0.4 * n0) * mix(1.0, c7, 0.5 * faded);
    // Match the horizontal blade fade in pbr.vert. Keep the fine tip
    // texture, without casting broad dark patches as the camera moves.
    vec3 toEye = uCameraPos - pos;
    float nap = smoothstep(32.,49.,length(toEye.xz)) * (1.-smoothstep(2.,11.,noiseSpan))
              * (1.-smoothstep(.04,.48,abs(paved))) * (1.-smoothstep(.09,.26,slope))
              * (1.-smoothstep(950.,1150.,h));
    float graze = 1.-clamp(dot(geomN,normalize(toEye+vec3(0.,.001,0.))),0.,1.);
    grassDetail += nap*(.095*(tufts-.5) + .035*graze*graze);
    grass *= 1. + grassDetail/(1. + 4.*abs(grassDetail));
    grass = mix(grass, earth, bare * (1.0 - park));
    sandC *= 1.0 + m * (0.05 + 0.06 * faded);

                                                                                         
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
        const float s = 1.0 / (3.0 * kMaterialTile);                   
        vec3 ux = vec3(pos.zy * s, float(kRockLayer)), uy = vec3(pos.xz * s, float(kRockLayer));
        vec3 uz = vec3(pos.xy * s, float(kRockLayer));
        vec4 a = w.x * texture(uAlbedo, ux) + w.y * texture(uAlbedo, uy) +
                 w.z * texture(uAlbedo, uz);
                                                                                                
                                                                                              
                                        
        const mat2 turn = mat2(0.8, 0.6, -0.6, 0.8);
        const float s2 = 1.0 / 23.3;
        vec4 a2 = w.x * texture(uAlbedo, vec3(turn * pos.zy * s2, float(kRockLayer))) +
                  w.y * texture(uAlbedo, vec3(turn * pos.xz * s2, float(kRockLayer))) +
                  w.z * texture(uAlbedo, vec3(turn * pos.xy * s2, float(kRockLayer)));
                                                                                                 
        float rockMean = max(luma(textureLod(uAlbedo, vec3(0.5, 0.5, float(kRockLayer)), 12.0).rgb), 1e-3);
        a.rgb *= clamp(luma(a2.rgb) / rockMean, 0.4, 1.6);
        a.rgb *= (0.8 + 0.4 * n4) * mix(vec3(0.74, 0.82, 0.91), vec3(1.32, 1.03, 0.72), cover * inland);
                                                                                        
                                                                                       
        float face = smoothstep(0.3, 0.7, slope);
        float strata = 0.6 * terrainNoise(vec2(h / 3.2 + 1.5 * wobble, 0.5), heightSpan / 3.2) + 0.4 * terrainNoise(vec2(h / 11.0 + n3, 7.5), heightSpan / 11.0);
        a.rgb *= mix(1., .78 + .37*strata, face);
        a.rgb *= mix(1.05, 0.72, smoothstep(0.35, 0.9, slope));
        a.rgb *= mix(1.0, 0.68, smoothstep(1100.0, 1700.0, h));
        float rubble = smoothstep(0.25, 0.75, n0);
        a.rgb *= mix(1.0, 0.75 + 0.5 * rubble, (1.0 - face) * (1.0 - faded));
        float lichen = smoothstep(0.55, 0.75, terrainNoise(r1 * world / 6.0 + 3.0, noiseSpan / 6.0));
        a.rgb = mix(a.rgb, a.rgb * vec3(0.85, 0.95, 0.7), 0.6 * lichen);
        a.rgb *= 1.0 + m * (0.06 + 0.08 * faded);
        vec4 dx = texture(uDetail, ux), dy = texture(uDetail, uy), dz = texture(uDetail, uz);
        vec2 tx = dx.xy * 2.0 - 1.0, ty = dy.xy * 2.0 - 1.0, tz = dz.xy * 2.0 - 1.0;
        vec3 rn = normalize(geomN + w.x * vec3(0.0, tx.y, tx.x) + w.y * vec3(ty.x, 0.0, ty.y) +
                            w.z * vec3(tz.x, tz.y, 0.0));
        float ao = w.x * dx.b + w.y * dy.b + w.z * dz.b;


        float distantRock = upland * smoothstep(0.7, 5.0, noiseSpan);
        vec3 stone = rockMean * vec3(0.94, 0.98, 1.02) * mix(0.88, 1.10, n3);
        a.rgb = mix(a.rgb, stone, 0.22 * distantRock);
        rn = normalize(mix(rn, geomN, 0.2 * distantRock));
        t.albedo = mix(t.albedo, a.rgb, rock);
        t.roughness = mix(t.roughness, a.a, rock);
        t.occlusion = mix(t.occlusion, ao, rock);
        t.n = normalize(mix(t.n, rn, rock));
    }
    if (paved < 0.0) {
                                                                                             
        float urban = min(-paved, 1.0) * (1.0 - park) * (1.0 - sand) * (1.0 - rock);
        vec3 concreteUV = vec3(uv, float(kConcreteLayer));
        vec4 concrete = texture(uAlbedo, concreteUV);
        vec4 detail = texture(uDetail, concreteUV);
        vec3 city = concrete.rgb * (0.72 * mix(.9, 1.08, n3));
        t.albedo = mix(t.albedo, city, urban);
        t.roughness = mix(t.roughness, concrete.a, urban);
        t.occlusion = mix(t.occlusion, detail.b, urban);
        t.n = normalize(mix(t.n, frame * tangentNormal(detail), urban));
    } else if (paved > 0.0) {                                                         
        float p = smoothstep(0.4, 0.6, paved + 0.2 * (n2 - 0.5));
        TerrainSurface slab = pavedSlab(world, uv, frame);
        t.albedo = mix(t.albedo, slab.albedo, p);
        t.roughness = mix(t.roughness, slab.roughness, p);
        t.occlusion = mix(t.occlusion, slab.occlusion, p);
        t.n = normalize(mix(t.n, slab.n, p));
    }
                                                                       
                                                                           
    if (h>70. && (geomN.y<.98 || rock>.05) && paved<=0.)
        mountainSurface(t,world,h,geomN,max(noiseSpan,heightSpan),n3,meadowPatch,rock,wobble,length(uCameraPos-pos));
    if (!farTile && forest > .18 && paved <= 0. && uWeather.x < .995) {
        float stand = smoothstep(.18,.67,forest) * (1.-smoothstep(115.,395.,length(toEye)));
        stand *= (1.-sand)*(1.-rock)*(1.-park)*(1.-smoothstep(.16,.31,slope));
        float pine = clamp(vPineCover / forest,0.,1.);
        forestFloor(t,pos.xz,frame,dx,dy,stand,pine,lush,n5,n1,n0);
    }
    if (h > 1150.0) {
        float shelter = 0.5 - 0.5 * dot(geomN.xz, vec2(0.55, -0.83));
        float rolls = terrainNoise(r3 * world / 240.0, noiseSpan / 240.0);
        float wind = terrainNoise(r4 * world / 650.0 + vec2(20.0, 6.0), noiseSpan / 650.0);
        float snowline = 1640.0 + 300.0 * (wind - shelter) + 115.0 * (rolls - 0.5);
        float steepness = 1.0 - geomN.y;
        float hold = 0.08 + 0.21 * shelter + 0.15 * rolls;
        // Snow fills the shelves and leaves the steeper ribs visible.
        float ledge = .37*(t.n.y-geomN.y)*(1.-smoothstep(18.,68.,noiseSpan));
        float retain = 1.0 - smoothstep(hold, hold + 0.22, steepness-ledge);
        float snow = smoothstep(snowline - 160.0, snowline + 140.0, h) * retain;
        float ice = smoothstep(0.51, 0.73, rolls) * smoothstep(0.4, 0.67, shelter);
        ice *= 1.0 - smoothstep(0.07, 0.28, steepness);
        vec3 snowTone = vec3(0.73, 0.79, 0.83) * (0.90 + 0.19 * n3);
        vec3 iceTone = vec3(0.28, 0.44, 0.52) * (0.87 + 0.24 * rolls);
        t.albedo = mix(t.albedo, mix(snowTone, iceTone, ice), snow);
        t.roughness = mix(t.roughness, mix(0.80, 0.32, ice), snow);
        t.n = normalize(mix(t.n, geomN, snow * 0.62));
    }
                                                                                 
                                                                            
    if (uWeather.x > .001) {
        // Wind-exposed ridges and steep rock retain less. Reuse the same
        // filtered terrain bands from boot height to the last horizon tile.
        float shelter = .5 - .5 * dot(geomN.xz, vec2(.55,-.83));
        float hold = geomN.y + .24 * (shelter - .5) + .21 * wobble + .10 * (n4 - .5);
        float depth = smoothstep(.30,.78,hold) * smoothstep(.08,.75,h + .19 * wobble);
        float cleared = .39 * smoothstep(.22,.74,abs(paved));
        float coverSnow = uWeather.x * depth * (1. - cleared);
        float drift = .84 + .13 * n3 + .095 * n5 + .035 * n0;
        vec3 powder = vec3(.71,.76,.81) * drift;
        // Keep relief on snowfields as well as exposed stone.
        powder *= .93 + .22 * clamp(luma(t.albedo), .02, .62);
        // Coarse terrain loses relief under diffuse light. Keep snow on
        // the crests brighter than the sheltered slopes below them.
        float distant = smoothstep(450.,4800.,length(uCameraPos-pos));
        float exposure = clamp(.58*geomN.y+.42*dot(geomN.xz,vec2(.55,-.83)),0.,1.);
        powder *= mix(vec3(1.),vec3(.53,.58,.64)+.30*exposure,
                      distant*smoothstep(.15,.72,uWeather.z));
        t.albedo = mix(t.albedo, powder, coverSnow);
        t.n = normalize(mix(t.n, geomN, .68 * coverSnow));
        t.roughness = mix(t.roughness, .86, coverSnow);
    }
    if (forest > 0.08 && sand < 1.0) {
        float distanceToEye = length(uCameraPos-pos);
        float handoff = farTile ? 1.0 : max(uFieldProxyWeight, treeCanopyBlend(distanceToEye));
        float pooled = max(handoff, smoothstep(1800.,2800.,distanceToEye));
        if (pooled <= 0.) return t;
        float crowns = mix(0.60 * n1 + 0.40 * n4, meadowPatch, smoothstep(2.0, 14.0, span));
        float habitat = (1.-sand)*(1.-smoothstep(980.,1260.,h))*smoothstep(.39,.77,geomN.y);
        if ((uDebugOff & 64u)==0u) {
            forestView(t,pos,geomN,forest,habitat,handoff,pooled,crowns,n3,n4,span,belt,abs(paved));
            return t;
        }
        // Original fixed canopy colour for matched --off forest-view captures.
        float weight = smoothstep(0.08, 0.62, forest) * habitat;
        vec3 canopy = mix(vec3(0.032, 0.057, 0.031), vec3(0.074, 0.111, 0.054), crowns);
        canopy *= uForestTone.rgb;
        weight *= uForestTone.w;
        float shade = (uDebugOff & 32u)==0u ? weight * pooled : 0.;
        float gaps = smoothstep(.3,.73,.68*crowns+.32*n3);
        t.albedo = mix(t.albedo, canopy, weight * handoff);
        t.albedo *= 1. - shade * mix(.39, mix(.52,.21,gaps),handoff);
        t.occlusion *= 1. - .18*shade;
        t.roughness = mix(t.roughness,.96,shade);
    }
    return t;
}
