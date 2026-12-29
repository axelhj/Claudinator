                                                                                          
                                                                                            
                                                                                               
                                                                                                
                                                                                              
                                                                                    
                                                                            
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

// Widebody strips, taxiways and stands stay legible in the low-detail
// terrain mesh too. Their UV origins are set by gen/hub_apron.hpp.
// Integrate the paint across a pixel and give distant thin lines a
// slight minimum width, so they do not blink out on a shallow approach.
float hubStripe(float position, float width, float footprint) {
    float h = max(.5 * width, min(1.5, .15 * footprint));
    vec2 ends = clamp(position + vec2(-.5, .5) * footprint, -h, h);
    return (ends.y - ends.x) / footprint;
}

void hubMarkings(vec2 uv, uint layer, inout vec3 base) {
    if (layer == kCropMaterial) {
        float rows = clamp(cos(uv.x * (PI / 19.)) * 3., -1., 1.);
        base *= 1. + .17 * rows * (1. - smoothstep(7., 26., fwidth(uv.x)));
        return;
    }
    if (uv.x < 1100.) return;
    vec2 px = max(fwidth(uv), vec2(.001));
    float white = 0., yellow = 0.;
    if (layer == kAsphaltMaterial) {
        bool secondary = uv.x > 1300.;
        float x = abs(uv.x - (secondary ? 1400. : 1200.));
        float approach = (secondary ? 1600. : 2200.) - abs(uv.y);
        float junction = abs(uv.y + (secondary ? 0. : 670.));
        if (junction > 31.) white = hubStripe(x - 28.8, .9, px.x);
        if (approach >= 140.) {
            float dash = hubStripe(mod(uv.y + 20., 50.) - 25., 30., px.y);
            white = max(white, hubStripe(x, 1.15, px.x) * dash);
        }
        // Threshold piano keys merge into a white bar in the distance.
        float keys = hubStripe(mod(x, 3.) - 1.5, 1.8, px.x);
        keys = mix(keys, .6, smoothstep(1., 3., px.x));
        if (x >= 3. && x <= 27.) white = max(white, keys * hubStripe(approach - 21., 30., px.y));
        float aim = hubStripe(approach - 300., 30., px.y) * hubStripe(x - 9.6, 5.4, px.x);
        white = max(white, aim);
        float touch = hubStripe(mod(approach - 75., 150.) - 75., 22., px.y);
        if (approach < 940. && abs(approach - 300.) > 40. && junction > 35.)
            white = max(white, touch * hubStripe(x - 14., 2.4, px.x));
        float rubber = (1. - smoothstep(300., 950., approach)) * smoothstep(60., 170., approach);
        base *= 1. - .35 * rubber * (1. - smoothstep(.3, 2.4, abs(x - 4.5)));
    } else if (uv.x < 1300.) {
        yellow = hubStripe(uv.x - 1200., .44, px.x);
    } else {
        vec2 p = uv - vec2(4000., 0.);
        if (p.x > 500.) {
            float bay = abs(mod(p.x - 536., 92.) - 46.);
            if (p.y > 136. && p.y < 195. && p.x > 536. && p.x < 904.)
                white = hubStripe(bay - 36., .46, px.x);
            if (p.y >= 102. && p.y < 187. && p.x > 536. && p.x < 904.)
                yellow = hubStripe(bay, .4, px.x);
            if (p.y < 102.) yellow = hubStripe(abs(p.x - 717.5) - 192.5, .4, px.x);
            if (p.x < 910.) yellow = max(yellow, hubStripe(p.y - 102., .4, px.y));
            base = mix(base, vec3(.65,.044,.023), hubStripe(p.y - 201.35, .7, px.y));
        } else {
            if (p.x > 267.) yellow = hubStripe(p.y - 102., .4, px.y);
            if (p.x < -90. && p.y < 106.) yellow = hubStripe(abs(p.x + 187.5) - 42.5, .44, px.x);
            if (p.y > 104. && p.y < 176. && p.x < -90.)
                white = hubStripe(abs(abs(p.x + 187.5) - 42.5) - 36., .3, px.x);
        }
    }
    base = mix(base, vec3(.98,.61,.025), clamp(yellow, 0., 1.));
    base = mix(base, vec3(.85,.85,.82), clamp(white, 0., 1.));
}
