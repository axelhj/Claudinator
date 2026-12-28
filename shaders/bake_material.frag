#version 460 core
#include "draw.glsl"
                                                                                       
                                                                                      
                                                                                          
#include "common.glsl"
#include "noise.glsl"


layout(location = 0) out vec4 oAlbedo;                                         
layout(location = 1) out vec4 oDetail;                                           

const int GROUND = 0, ASPHALT = 1, CONCRETE = 2, BRICK = 3, CLAPBOARD = 4, TRIM_PAINT = 5,
          SHINGLES = 6, CORRUGATED = 7, STANDING_SEAM = 8, ALUMINUM = 9, GLASS = 10, SAND = 11,
          ROCK = 12, FENCE = 13, HEDGE = 14, CROP = 15, LEAVES = 16, BARK = 17, IMPOSTOR = 18,
          CAR_PAINT = 19, RUBBER = 20, SKIN = 21, CLOTH = 22, DENIM = 23, PLAID = 24,
          PAVING = 25, KERB = 26, SIGN = 27, LAMP = 28, CAR_GLASS = 29, DIRT_TRACK = 30,
          FLOOR_BOARDS = 31, FLOOR_TILE = 32, FOREST_FLOOR = 34;

struct Surface {
    vec3 albedo;
    float roughness;
    float height;                                                
    float ao;
    float metallic;
};

                                                                                        
float noise(vec2 p, ivec2 cells, int salt) {
    return periodicNoise(p / kMaterialTile * vec2(cells), cells, salt);
}
float noise(vec2 p, int cells, int salt) { return noise(p, ivec2(cells), salt); }

                                                  
float fbm(vec2 p, int cells, int salt) {
    float sum = 0.0, amp = 0.5;
    for (int o = 0; o < 4; ++o, cells *= 2, amp *= 0.5) sum += amp * noise(p, cells, salt + o);
    return sum / 0.9375;
}

                                                                                               
                                                                                      
float voronoiEdge(vec2 p, int cells, int salt, out float tone);
float voronoiEdge(vec2 p, int cells, int salt) {
    float tone;
    return voronoiEdge(p, cells, salt, tone);
}

                                                     
float voronoiEdge(vec2 p, int cells, int salt, out float tone) {
    vec2 q = p / kMaterialTile * float(cells);
    ivec2 base = ivec2(floor(q));
    ivec2 period = ivec2(cells);
    vec2 nearest = vec2(0.0), points[9];
    float best = 1e9;
    for (int i = 0; i < 9; ++i) {
        ivec2 c = base + ivec2(i % 3 - 1, i / 3 - 1);
        points[i] = vec2(c) + vec2(hash(c, period, salt), hash(c, period, salt + 1)) * 0.9 + 0.05;
        float d = dot(points[i] - q, points[i] - q);
        if (d < best) best = d, nearest = points[i], tone = hash(c, period, salt + 2);
    }
    float edge = 1e9;                                                    
    for (int i = 0; i < 9; ++i) {
        vec2 o = points[i] - nearest;
        if (dot(o, o) < 1e-6) continue;
        edge = min(edge, dot(q - 0.5 * (nearest + points[i]), normalize(o)) * -1.0);
    }
    return edge;
}

                                                                                                
                                                                                     
ivec2 bond(vec2 p, int cols, int rows, out vec2 local) {
    vec2 size = kMaterialTile / vec2(cols, rows);
    int row = int(floor(p.y / size.y));
    float x = p.x / size.x + 0.5 * float(row & 1);
    local = vec2(fract(x), fract(p.y / size.y)) * size;
    return ivec2(int(floor(x)), row);
}

                                                                                            
                                                                                           
void cloth(inout Surface s, vec2 p) {
    float fold = 1.0 - abs(2.0 * noise(p + vec2(0.0, 0.03 * fbm(p, 8, 381)), ivec2(4, 36), 380) - 1.0);
    float many = smoothstep(0.35, 0.75, fbm(p, 4, 385));                            
    float crease = fold * fold * many;
    s.height += 0.008 * crease;
    s.albedo *= 0.86 + 0.2 * crease;
    s.ao = min(s.ao, 0.7 + 0.3 * mix(1.0, fold, many));
}

Surface material(int id, vec2 p) {
    p = mod(p, kMaterialTile);
    Surface s = Surface(vec3(0.8), 0.5, 0.0, 1.0, 0.0);
    if (id == GROUND) {
                                                                                             
        float patches = fbm(p, 8, 1), fine = fbm(p, 64, 10);
        vec3 grass = vec3(0.10, 0.16, 0.05), dirt = vec3(0.15, 0.14, 0.08);
        s.albedo = mix(grass, dirt, 0.4 * smoothstep(0.3, 0.8, patches)) * (0.8 + 0.4 * fine);
        s.roughness = 0.95;

        vec2 bent = p + vec2(0.16 * patches, 0.11 * fine);
        float blades = max(noise(bent, ivec2(130, 23), 12), noise(bent.yx, ivec2(97, 19), 13));
        float crown = smoothstep(0.36, 0.83, blades);
        s.height = 0.036 * patches + 0.026 * crown + 0.008 * fine;
        s.ao = mix(0.57, 1.0, 0.72 * crown + 0.28 * patches);
        s.albedo *= mix(vec3(0.61, 0.76, 0.64), vec3(1.09, 1.14, 0.92), crown);
    } else if (id == ASPHALT) {
        float binder = fbm(p, 16, 20), grit = noise(p, 512, 30);
        float stone = smoothstep(0.62, 0.88, noise(p, 192, 31));
        vec3 tar = vec3(0.065, 0.059, 0.052) * mix(0.8, 1.18, binder);
        vec3 aggregate = vec3(0.20, 0.183, 0.159) * mix(0.7, 1.2, grit);
        s.albedo = mix(tar, aggregate, 0.75 * stone);
        s.roughness = 0.96 - 0.12 * stone;
        s.height = 0.002 * stone + 0.0007 * grit;
    } else if (id == DIRT_TRACK) {
        float dust = fbm(p, 7, 400), grains = noise(p, 384, 407);
        float pebble = smoothstep(0.57, 0.82, noise(p, 96, 408));
        vec3 soil = mix(vec3(0.13, 0.090, 0.055), vec3(0.31, 0.238, 0.147), dust);
        vec3 stone = vec3(0.33, 0.29, 0.225) * (0.65 + 0.55 * grains);
        s.albedo = mix(soil, stone, pebble * 0.8) * (0.9 + 0.22 * grains);
        s.roughness = 0.93 - 0.13 * pebble;
        s.height = 0.004 * dust + 0.006 * pebble + 0.001 * grains;
        s.ao = 1.0 - 0.17 * smoothstep(0.65, 0.9, pebble) * (1.0 - grains);
    } else if (id == FLOOR_BOARDS) {
        vec2 local;
        ivec2 board = bond(p, 2, 14, local);
        vec2 size = kMaterialTile / vec2(2, 14);
        vec2 edge = min(local, size - local);
        float seam = 1.0 - smoothstep(0.0015, 0.007, min(edge.x, edge.y));
        float knot = noise(p, ivec2(6, 21), 413);
        float grain = noise(p + vec2(0.0, 0.026 * knot), ivec2(8, 166), 416);
        float tone = hash(board, ivec2(2, 14), 418);
        vec3 timber = mix(vec3(0.18, 0.093, 0.041), vec3(0.49, 0.29, 0.137), tone);
        s.albedo = timber * (0.73 + 0.42 * grain) * (1.0 - 0.52 * seam);
        s.roughness = 0.43 + 0.16 * grain + 0.12 * seam;
        s.height = 0.0007 * grain - 0.0035 * seam;
        s.ao = 1.0 - 0.25 * seam;
    } else if (id == FLOOR_TILE) {
        const float side = kMaterialTile / 4.0;
        vec2 unit = p / side, local = fract(unit) * side;
        vec2 edge = min(local, side - local);
        float tile = smoothstep(0.003, 0.011, min(edge.x, edge.y));
        float patina = fbm(p, 17, 422);
        float tone = hash(ivec2(floor(unit)), ivec2(4), 426);
        vec3 ceramic = mix(vec3(0.27, 0.29, 0.28), vec3(0.70, 0.67, 0.60), 0.45 + 0.5 * tone);
        s.albedo = mix(vec3(0.13, 0.125, 0.117), ceramic * (0.84 + 0.28 * patina), tile);
        s.roughness = mix(0.9, 0.38 + 0.13 * patina, tile);
        s.height = 0.004 * tile + 0.001 * patina;
        s.ao = mix(0.68, 1.0, tile);
    } else if (id == CONCRETE) {
        float blotch = fbm(p, 4, 40), fine = fbm(p, 128, 50);
        s.albedo = vec3(0.42, 0.41, 0.39) * (0.8 + 0.3 * blotch) * (0.9 + 0.2 * fine);
        s.roughness = 0.85;
        s.height = 0.001 * fine;
    } else if (id == BRICK) {
        vec2 local;
        ivec2 unit = bond(p, 9, 26, local);                        
        vec2 size = kMaterialTile / vec2(9, 26);
        vec2 edge = min(local, size - local);
        float brick = smoothstep(0.004, 0.007, min(edge.x, edge.y));                         
        float r = hash(unit, ivec2(9, 26), 60), fine = fbm(p, 128, 70);
        vec3 face = mix(vec3(0.28, 0.08, 0.045), vec3(0.45, 0.17, 0.09), r);
        face *= 0.85 + 0.3 * fine;
        vec3 mortar = vec3(0.42, 0.40, 0.37) * (0.9 + 0.2 * fine);
        s.albedo = mix(mortar, face, brick);
        s.roughness = mix(0.95, 0.8, brick);
        s.height = mix(-0.008, 0.0, brick) + 0.0006 * fine;
        s.ao = mix(0.65, 1.0, brick);
    } else if (id == CLAPBOARD) {
        const int rows = 16;
        float y = p.y * float(rows) / kMaterialTile;
        float f = fract(y);                                  
        float grain = noise(p, ivec2(5, 96), 80);
        float wear = noise(p, ivec2(7, 6), 82);
        float board = hash(ivec2(0, int(y)), ivec2(1, rows), 84);
        float lip = smoothstep(0.0, 0.075, f);
        float overlap = smoothstep(0.82, 1.0, f);
        s.albedo = vec3(0.82) * (0.92 + 0.12 * board + 0.07 * grain - 0.1 * wear);
        s.albedo *= 1.0 - overlap * (0.16 + 0.15 * wear);
        s.roughness = 0.78 + 0.17 * wear;
        s.height = 0.017 * lip * (1.0 - f) + 0.0012 * grain;
        s.ao = 1.0 - 0.42 * overlap;
    } else if (id == TRIM_PAINT) {
        float n = noise(p, 64, 90);
        s.albedo = vec3(0.85) * (0.98 + 0.04 * n);
        s.roughness = 0.62 + 0.08 * n;
        s.height = 0.0004 * n;
    } else if (id == SHINGLES) {
        vec2 local;
        ivec2 unit = bond(p, 6, 14, local);                                 
        float w = kMaterialTile / 6.0, f = local.y / (kMaterialTile / 14.0);
        float slot = 1.0 - smoothstep(0.002, 0.005, min(local.x, w - local.x));
        float granules = noise(p, 512, 100);
        float shade = 0.86 + 0.28 * hash(unit, ivec2(6, 14), 110);
        float lap = smoothstep(0.84, 1.0, f);
        s.albedo = vec3(0.10, 0.10, 0.105) * shade * (0.72 + 0.56 * granules) * (1.0 - 0.32 * lap - 0.5 * slot);
        s.roughness = 0.88 + 0.10 * granules;
        s.height = -0.008 * f - 0.005 * slot + 0.001 * granules;
        s.ao = 1.0 - 0.36 * lap - 0.32 * slot;
    } else if (id == CORRUGATED) {
        float rib = cos(2.0 * PI * p.x / (kMaterialTile / 26.0));                
        float spangle = noise(p, 64, 120), streak = noise(p, ivec2(32, 2), 130);
        s.albedo = vec3(0.56, 0.57, 0.58) * (0.85 + 0.15 * spangle) * (0.9 + 0.1 * streak);
        s.metallic = 1.0;
        s.roughness = 0.35 + 0.2 * spangle;
        s.height = 0.009 * (rib - 1.0);               
        s.ao = 0.85 + 0.15 * (0.5 + 0.5 * rib);
    } else if (id == STANDING_SEAM) {
        float x = fract(p.x / (kMaterialTile / 4.0)) * (kMaterialTile / 4.0);                
        float d = min(x, kMaterialTile / 4.0 - x);
        float seam = 1.0 - smoothstep(0.006, 0.014, d);
        float rib = 1.0 - smoothstep(0.0, 0.01, abs(abs(x - 0.25) - 0.08));                   
        s.albedo = vec3(0.6) * (0.97 + 0.06 * noise(p, 16, 140));
        s.roughness = 0.35;
        s.height = 0.02 * seam + 0.0015 * rib;
    } else if (id == ALUMINUM) {
        float brushed = noise(p, ivec2(2, 1024), 150);
        s.albedo = vec3(0.91, 0.92, 0.92);
        s.metallic = 1.0;
        s.roughness = 0.25 + 0.1 * brushed;
    } else if (id == GLASS || id == CAR_GLASS) {
        s.albedo = vec3(0.03, 0.045, 0.05);                                  
        s.roughness = 0.04;
    } else if (id == SAND) {
                                                                                 
        float grains = noise(p, 256, 160), patches = fbm(p, 4, 170);
        float ripple = sin(2.0 * PI * (p.y / kMaterialTile * 8.0 + 1.5 * noise(p, 4, 180)));
        ripple *= smoothstep(0.3, 0.8, noise(p, 3, 185));                               
        s.albedo = vec3(0.45, 0.39, 0.29) * (0.88 + 0.16 * patches) * (0.92 + 0.16 * grains);
        s.roughness = 0.9;
        s.height = 0.0015 * ripple + 0.0008 * grains;
    } else if (id == ROCK) {
                                                                                              
                                                                                            
                                                                      
        float big = fbm(p, 4, 190), mid = fbm(p, 12, 205), fine = fbm(p, 64, 200);
        vec2 q = p + 0.3 * vec2(fbm(p, 5, 220) - 0.5, fbm(p, 5, 230) - 0.5);                
        float ridge = abs(fbm(q, 5, 210) - 0.5), hair = abs(fbm(q, 13, 240) - 0.5);
        float crack = (1.0 - smoothstep(0.0, 0.016, ridge)) * smoothstep(0.4, 0.6, fbm(p, 3, 245)) +
                      0.45 * (1.0 - smoothstep(0.0, 0.01, hair)) * smoothstep(0.5, 0.7, fbm(p, 6, 250));
        crack = min(crack, 1.0);
        float pits = smoothstep(0.74, 0.82, noise(p, 96, 255));
        s.albedo = mix(vec3(0.12, 0.115, 0.105), vec3(0.22, 0.2, 0.175), big) * (0.75 + 0.5 * mid) * (0.88 + 0.24 * fine);
        s.albedo *= (1.0 - 0.4 * crack) * (1.0 - 0.25 * pits);
        s.roughness = 0.85;
        s.height = 0.05 * big + 0.02 * mid + 0.008 * fine - 0.015 * crack - 0.004 * pits;
        s.ao = 1.0 - 0.35 * crack - 0.15 * pits;
    } else if (id == FENCE) {
                                                                                   
        float grain = noise(vec2(p.x, p.y * 24.0), ivec2(4, 96), 250), n = noise(p, 32, 255);
        s.albedo = vec3(0.8) * (0.93 + 0.08 * grain + 0.03 * n);
        s.roughness = 0.6;
        s.height = 0.0004 * grain;
    } else if (id == HEDGE) {
                                                                               
        float leaves = 1.0 - voronoiEdge(p, 24, 260), clumps = fbm(p, 6, 265);
        float tips = noise(p, 96, 270);
        s.albedo = mix(vec3(0.03, 0.06, 0.02), vec3(0.12, 0.2, 0.06), smoothstep(0.55, 0.95, leaves));
        s.albedo *= 0.75 + 0.5 * clumps + 0.15 * tips;
        s.roughness = 0.8;
        s.height = 0.03 * leaves + 0.02 * clumps;
        s.ao = 0.55 + 0.45 * smoothstep(0.4, 0.9, leaves);
    } else if (id == CROP) {
                                                                                               
                                                  
        float row = 0.5 + 0.5 * cos(p.x * 3.14159265 * 3.0);
        float tufts = noise(vec2(p.x, p.y), ivec2(12, 48), 280), n = fbm(p, 8, 285);
        float plant = smoothstep(0.25, 0.8, row) * (0.7 + 0.3 * tufts);
        s.albedo = mix(vec3(0.42, 0.36, 0.3), vec3(1.0), plant) * (0.85 + 0.3 * n);
        s.roughness = 0.9;
        s.height = 0.05 * row + 0.02 * tufts * row;
        s.ao = 0.6 + 0.4 * row;
    } else if (id == LEAVES) {
                                                                              
        float leaves = 1.0 - voronoiEdge(p, 16, 290), patches = fbm(p, 4, 295);
        float n = noise(p, 64, 298);
        s.albedo = mix(vec3(0.035, 0.07, 0.02), vec3(0.09, 0.15, 0.035), smoothstep(0.5, 0.95, leaves));
        s.albedo *= 0.8 + 0.35 * patches + 0.1 * n;
        s.roughness = 0.88;
        s.height = 0.01 * leaves;
        s.ao = 0.75 + 0.25 * leaves;
    } else if (id == BARK) {
                                                                                             
        float ridge = noise(vec2(p.x, p.y), ivec2(10, 3), 300), fine = fbm(p, 32, 305);
        float furrow = smoothstep(0.35, 0.6, ridge);
        float lichen = smoothstep(0.62, 0.8, fbm(p, 4, 308));
        s.albedo = mix(vec3(0.05, 0.04, 0.03), vec3(0.16, 0.13, 0.1), furrow) * (0.85 + 0.3 * fine);
        s.albedo = mix(s.albedo, vec3(0.22, 0.24, 0.17), 0.5 * lichen);
        s.roughness = 0.9;
        s.height = 0.012 * furrow + 0.002 * fine;
        s.ao = 0.6 + 0.4 * furrow;
    } else if (id == CAR_PAINT) {
                                                 
        s.albedo = vec3(0.85);
        s.roughness = 0.16;
        s.height = 0.00005 * noise(p, 128, 310);
    } else if (id == RUBBER) {
        s.albedo = vec3(0.035) * (0.9 + 0.2 * noise(p, 64, 320));
        s.roughness = 0.85;
    } else if (id == SKIN) {
                                                                                               
                                                         
        float n = fbm(p, 32, 330), pores = noise(p, 512, 335), bumps = fbm(p, 128, 337), oil = fbm(p, 16, 338);
        s.albedo = vec3(0.85) * (0.95 + 0.07 * n) * (0.98 + 0.03 * bumps);
        s.roughness = 0.42 + 0.14 * oil + 0.08 * pores;
        s.height = 0.0002 * pores + 0.0005 * bumps;
    } else if (id == CLOTH) {
                                                                                          
        float rib = 0.5 + 0.5 * cos(2.0 * PI * p.x / (kMaterialTile / 128.0));
        float fuzz = noise(p, 256, 340), blotch = fbm(p, 8, 345);
        s.albedo = vec3(0.82) * (0.88 + 0.08 * rib + 0.08 * fuzz) * (0.95 + 0.08 * blotch);
        s.roughness = 0.92;
        s.height = 0.0006 * rib + 0.0003 * fuzz;
        cloth(s, p);
    } else if (id == DENIM) {
                                                                                                    
        float wale = 0.5 + 0.5 * cos(2.0 * PI * (p.x + p.y) / (kMaterialTile / 160.0));
        float slub = noise(vec2(p.x, p.y), ivec2(128, 16), 350), fade = fbm(p, 4, 355);
        s.albedo = vec3(0.85) * (0.78 + 0.16 * wale + 0.1 * slub) * (0.88 + 0.22 * fade);
        s.roughness = 0.88;
        s.height = 0.0008 * wale;
        cloth(s, p);
    } else if (id == PLAID) {
                                                                                        
                                               
        vec2 f = fract(p / (kMaterialTile / 28.0));
        float bandX = step(f.x, 0.38), bandY = step(f.y, 0.38);
        float line = max(step(abs(f.x - 0.69), 0.03), step(abs(f.y - 0.69), 0.03));
        float shade = (1.0 - .38 * bandX) * (1.0 - .38 * bandY);
        s.albedo = vec3(0.85) * mix(shade, 1.15, line) * (0.92 + 0.12 * noise(p, 256, 360));
        s.roughness = 0.95;
        s.height = 0.0004 * noise(p, 256, 365);
        cloth(s, p);
    } else if (id == PAVING) {
                                                                                             
                                                                                   
        float brush = noise(p * vec2(1.0, 0.04), ivec2(256, 8), 370);
        float grit = noise(p, 512, 375), blotch = fbm(p, 8, 380);
        s.albedo = vec3(0.41, 0.4, 0.38) * (0.86 + 0.2 * blotch) * (0.94 + 0.1 * grit) * (0.97 + 0.06 * brush);
        s.roughness = 0.9;
        s.height = 0.0006 * brush + 0.0008 * grit;
        s.ao = 1.0 - 0.15 * step(0.88, grit);
    } else if (id == KERB) {
                                                    
        float grain = noise(p, 512, 390), coarse = noise(p, 128, 395);
        float dark = step(0.78, grain), light = step(grain, 0.12);
        s.albedo = vec3(0.36, 0.36, 0.35) * (0.9 + 0.2 * coarse) * (1.0 - 0.55 * dark + 0.4 * light);
        s.roughness = 0.75;
        s.height = 0.0005 * coarse;
    } else if (id == SIGN) {
                                                                       
        s.albedo = vec3(0.86);
        s.roughness = 0.35;
    } else if (id == LAMP) {
                                                                    
        s.albedo = vec3(0.9);
        s.roughness = 0.08;
        s.metallic = 0.3;
    }
    return s;
}

#include "bake_floor.glsl"

void main() {
    vec2 p = gl_FragCoord.xy / float(uSize) * kMaterialTile;
    if (uMaterial == FOREST_FLOOR) {
        bakeFloor(p);
        return;
    }
    // Keep the large material program in one loop body. Inlining it
    // five times made cold Metal pipeline creation prohibitively slow.
    // Flat sign and lamp layers need only the centre sample.
    const vec2 taps[5] = vec2[5](vec2(0),vec2(1,0),vec2(-1,0),vec2(0,1),vec2(0,-1));
    float e = kMaterialTile / float(uSize);
    int count = (uMaterial == SIGN || uMaterial == LAMP) ? 1 : 5;
    vec2 slope = vec2(0.);
    for (int i=0; i<count; ++i) {
        Surface s = material(uMaterial,p + e*taps[i]);
        if (i == 0) {
            oAlbedo = vec4(s.albedo, s.roughness);
            oDetail.zw = vec2(s.ao, s.metallic);
        } else slope += s.height*taps[i];
    }
    oDetail.xy = normalize(vec3(-slope, 2.*e)).xy*.5+.5;
}
