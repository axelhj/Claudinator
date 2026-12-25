                                                                                          
                                                                                            
                                                                                               
                                                                                                
                                                                                              
                                                                                    
                                                                            
const uint kDirtTrackMaterial = 30u;
const uint kAsphaltMaterial = 1u;                        
const float kJunctionUv = 1000.0, kLane = 3.5;

float roadHash(vec2 c, uint salt) {
    ivec2 i = ivec2(c);
    return windowRand(windowHash(uint(i.x) * 0x2c1b3c6du ^ uint(i.y) * 0x297a2d39u), salt);
}

float roadNoise(vec2 p, uint salt) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(roadHash(i, salt), roadHash(i + vec2(1, 0), salt), f.x),
               mix(roadHash(i + vec2(0, 1), salt), roadHash(i + vec2(1, 1), salt), f.x), f.y);
}

                                                                                           
float resurfaced(float cell) {
    if (roadHash(vec2(cell, 0.0), 2u) > 0.22) return 0.0;
    float side = roadHash(vec2(cell, 0.0), 3u);
    return side < 0.2 ? -2.0 : side < 0.4 ? 2.0 : 1.0;
}
bool covers(float r, float x) {
    return r == 1.0 || (r != 0.0 && sign(x) == sign(r));
}

void asphalt(vec2 uv, inout vec3 base, inout float roughness, inout float occlusion, inout float metallic) {
    vec2 fw = max(fwidth(uv), vec2(1e-4));
    float px = max(fw.x, fw.y);
    float fade = 1.0 - smoothstep(0.03, 0.15, px);
    bool junction = uv.x >= kJunctionUv - 200.0;
    float x = junction ? uv.x - kJunctionUv : uv.x, y = uv.y, a = abs(x);
    base *= 0.92 + 0.16 * roadNoise(vec2(x / 9.0, y / 45.0), 1u);

                                                                                  
    float cell = floor(y / 40.0), r = junction ? 0.0 : resurfaced(cell);
    bool fresh = covers(r, x);
    if (fresh) {
        base *= 0.72;
        float f = y - cell * 40.0;
        float seam = 1e3;
        if (!covers(resurfaced(cell - 1.0), x)) seam = min(seam, f);
        if (!covers(resurfaced(cell + 1.0), x)) seam = min(seam, 40.0 - f);
        if (r != 1.0) seam = min(seam, a);
        float line = pavingLine(seam, 0.03, fw.y) * fade;
        base = mix(base, vec3(0.02), line);
        roughness = mix(roughness, 0.45, line);
    }

                                                                                         
    float pc = floor(y / 12.0), side = x < 0.0 ? 1.0 : 0.0;
    bool patched = false;
    if (!junction && roadHash(vec2(pc, side), 4u) < 0.16) {
        vec2 c = vec2(0.6 + 2.2 * roadHash(vec2(pc, side), 5u), (pc + 0.25 + 0.5 * roadHash(vec2(pc, side), 6u)) * 12.0);
        vec2 half_ = vec2(0.5 + 0.9 * roadHash(vec2(pc, side), 7u), 0.6 + 1.6 * roadHash(vec2(pc, side), 8u));
        vec2 d = abs(vec2(a, y) - c) - half_;
        float edge = max(d.x, d.y);
        patched = edge < 0.0;
        if (patched) base *= 0.68 + 0.1 * roadHash(vec2(pc, side), 9u);
        float line = pavingLine(abs(edge), 0.025, px) * fade;
        base = mix(base, vec3(0.018), line);
        roughness = mix(roughness, 0.45, line);
    }

                                                                                        
    if (!fresh && !patched) {
        float old = smoothstep(0.55, 0.8, roadNoise(vec2(x / 6.0, y / 30.0), 10u));
        old *= smoothstep(0.4, 0.55, roadNoise(vec2(x / 2.5, y / 3.0), 20u));                     
        float n = roadNoise(vec2(x / 1.7, y / 2.3), 11u) + 0.4 * roadNoise(vec2(x / 0.5, y / 0.6), 12u);
        float d = abs(n - 0.7) * 1.4;                            
        float tc = floor(y / 9.0);
        if (roadHash(vec2(tc, 1.0), 13u) < 0.35) {
            float at = (tc + 0.2 + 0.6 * roadHash(vec2(tc, 1.0), 14u)) * 9.0;
            d = min(d, abs(y - at - 0.25 * sin(x * 1.3 + 6.0 * roadHash(vec2(tc, 1.0), 15u))));
        }
        bool sealed = roadNoise(vec2(x / 4.0, y / 11.0), 16u) > 0.62;
        float crack = pavingLine(d, sealed ? 0.022 : 0.006, px) * fade * old;
        base = mix(base, sealed ? vec3(0.015) : base * 0.35, crack);
        roughness = mix(roughness, sealed ? 0.4 : roughness, crack);
        occlusion *= 1.0 - 0.3 * crack * float(!sealed);
    }

    if (junction) return;
                                                                                         
    float lc = kLane * (floor(a / kLane) + 0.5);
    float wheels = 1.0 - smoothstep(0.1, 0.35, abs(abs(a - lc) - 0.85));
    float oil = (1.0 - smoothstep(0.1, 0.45, abs(a - lc))) * (0.6 + 0.4 * roadNoise(vec2(a * 3.0, y / 4.0), 17u));
    base *= (1.0 + 0.08 * wheels) * (1.0 - 0.14 * oil);
    roughness -= 0.12 * wheels;

                                                        
    float mc = floor(y / 37.0);
    if (roadHash(vec2(mc, 2.0), 18u) < 0.3) {
        vec2 c = vec2(kLane * 0.5 * (roadHash(vec2(mc, 2.0), 19u) < 0.5 ? -1.0 : 1.0), (mc + 0.5) * 37.0);
        vec2 q = vec2(x, y) - c;
        float d = length(q);
        float cover = 1.0 - smoothstep(0.32 - px, 0.32 + px, d);
        if (cover > 0.0) {
            vec2 g = abs(fract(q * 8.0) - 0.5);
            float grid = step(0.3, max(g.x, g.y)) * fade;
            vec3 iron = vec3(0.07, 0.066, 0.062) * (1.0 - 0.35 * grid);
            base = mix(base, iron, cover);
            roughness = mix(roughness, 0.55, cover);
            metallic = mix(metallic, 0.4, cover);
        }
        float rim = pavingLine(abs(d - 0.34), 0.02, px) * fade;
        base = mix(base, vec3(0.02), rim);
    }
}

// Far ribbons carry the same offsets and road arc as the close marking mesh.
float paintStripe(float across, float footprint) {
    float a = clamp(across - footprint * 0.5, -0.07, 0.07);
    float b = clamp(across + footprint * 0.5, -0.07, 0.07);
    return (b - a) / footprint;
}

float dashIntegral(float arc, float period) {
    float cycles = floor(arc / period);
    return cycles * 3.0 + min(arc - cycles * period, 3.0);
}

float paintDash(float arc, float footprint, float period) {
    return (dashIntegral(arc + footprint * 0.5, period) - dashIntegral(arc - footprint * 0.5, period)) /
           footprint;
}

void farRoadPaint(vec2 uv, uint layoutCode, inout vec3 base) {
    vec2 footprint = max(fwidth(uv), vec2(0.001));
    float across = abs(uv.x);
    float yellow = 0.0, white = 0.0;
    if ((layoutCode & 1u) != 0u) {
        yellow = paintStripe(across - 1.5, footprint.x);
        white = paintStripe(across - 8.5, footprint.x) +
                paintStripe(across - 5.0, footprint.x) * paintDash(uv.y, footprint.y, 12.0);
    } else {
        if ((layoutCode & 2u) != 0u) yellow = paintStripe(across - 0.2, footprint.x);
        if ((layoutCode & 4u) != 0u)
            yellow = paintStripe(across, footprint.x) * paintDash(uv.y, footprint.y, 9.0);
        uint edge = layoutCode >> 3u;
        if (edge != 0u) white = paintStripe(across - float(edge) * 0.01, footprint.x);
    }
    base = mix(base, vec3(0.8, 0.55, 0.08), clamp(yellow, 0.0, 1.0));
    base = mix(base, vec3(0.85), clamp(white, 0.0, 1.0));
}

void dirtFinish(vec2 world, vec3 tint, inout vec3 base, inout float roughness) {
    float patchiness = roadNoise(world*.68, 0xD187u);
    if (tint.b > tint.r*1.1) {
        float grit = roadNoise(world*13., 0xA117u);
        base = mix(base,vec3(.36,.34,.31),smoothstep(.59,.82,grit)*.76);
        roughness = .96;
    } else if (tint.r < .75 && tint.b < tint.r*.95) {
        float wet = smoothstep(.34,.72,patchiness);
        base *= 1.-.43*wet;
        roughness = mix(.94,.24,wet);
    } else base *= .82+.36*patchiness;
}
