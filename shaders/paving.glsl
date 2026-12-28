                                                                                                
                                                                                                 
                                                                                             
                                                                                               
                        
                                                           
const uint kPavingMaterial = 25u, kKerbMaterial = 26u;                        
const float kKerbTop = 0.16, kSlab = 1.5;                    

                                                                                            
float pavingLine(float d, float w, float px) {
    return 1.0 - smoothstep(w - px, w + px, d);
}

// Keep aggregate colour, normals and occlusion on the same randomised
// patch. Explicit gradients avoid a blurry mip at slab and kerb boundaries.
vec4 pavingSample(vec2 uv, vec2 dx, vec2 dy, uint layer, mat3 frame, out vec3 n, out float occlusion) {
    vec3 tc = vec3(uv / kMaterialTile, float(layer));
    vec4 detail = textureGrad(uDetail, tc, dx, dy);
    vec2 tilt = detail.xy * 2. - 1.;
    n = normalize(frame * vec3(tilt, sqrt(max(1. - dot(tilt, tilt), 0.))));
    occlusion = detail.b;
    return textureGrad(uAlbedo, tc, dx, dy);
}

float kerbJoints(float along, float px) {
    float d = abs(fract(along + 0.5) - 0.5);
    return pavingLine(d, 0.004, px) * (1.0 - smoothstep(0.01, 0.04, px));
}

void paving(vec2 uv, vec3 geomN, vec3 worldPos, inout vec3 base, inout float roughness,
            inout float occlusion, inout vec3 n) {
    vec2 dx = dFdx(uv) / kMaterialTile, dy = dFdy(uv) / kMaterialTile;
    mat3 tbn = cotangentFrame(geomN, worldPos, uv);
    vec2 fw = fwidth(uv);
    float px = max(max(fw.x, fw.y), 1e-4);                       
    float fade = 1.0 - smoothstep(0.02, 0.1, px);                     
    float x = abs(uv.x);
    if (x < kKerbTop) {                                                                
        base = pavingSample(uv.yx, dx.yx, dy.yx, kKerbMaterial, mat3(tbn[1],tbn[0],tbn[2]), n, occlusion).rgb;
        roughness = 0.75;
        float joint = kerbJoints(uv.y, px);
        base *= 1.0 - 0.6 * joint;
        base *= mix(1.15, 1.0, smoothstep(0.0, 0.025, x));                                 
        float seam = pavingLine(kKerbTop - x, 0.006, px) * fade;                           
        base *= 1.0 - 0.55 * seam;
        occlusion *= 1.0 - 0.4 * seam;
        return;
    }
    vec2 q = vec2(x - kKerbTop, uv.y);
    vec2 cell = floor(q / kSlab);
    uint id = windowHash(uint(int(cell.x) + 7) * 0x2c1b3c6du ^ uint(int(cell.y) + 100000) * 0x297a2d39u);
    float h0 = windowRand(id, 1u), h1 = windowRand(id, 2u), h2 = windowRand(id, 3u), h3 = windowRand(id, 4u);
                                                             
    vec4 a = pavingSample(uv + vec2(h0, h1) * 37., dx, dy, kPavingMaterial, tbn, n, occlusion);
    base = a.rgb * (0.84 + 0.26 * h2) * mix(vec3(1.0), vec3(1.03, 1.0, 0.95), h3);
    roughness = a.a;
    if (h0 > 0.95) base *= 1.12, roughness = 0.78;                 
    else if (h0 < 0.06) base *= 0.82;                        
                                                                                               
                                                                                       
    vec2 f = (q / kSlab - cell) * kSlab, d2 = min(f, kSlab - f), fw2 = max(fw, vec2(1e-4));
    vec2 fade2 = 1.0 - smoothstep(vec2(0.03), vec2(0.15), fw2);
    float d = min(d2.x, d2.y);
    // Keep wear and moss continuous across the joint. Quantising a new
    // random value on each slab used to leave hard half-width green bars.
    float pore = .5, damp = 0.;
    if (d < .12 && fade > 0.) {
        pore = terrainNoise(q * 43., px * 43.);
        damp = terrainNoise(q * 2.8, px * 2.8);
    }
    float width = .005 + .005 * smoothstep(.43,.86,pore);
    float joint = max(pavingLine(d2.x, width, fw2.x) * fade2.x, pavingLine(d2.y, width, fw2.y) * fade2.y);
    float rim = (1. - smoothstep(.008,.085,d)) * fade;
    base *= (1. - .64 * joint) * (1. - (.063 + .19 * damp) * rim);
    occlusion *= 1. - .46 * joint;
    float spread = smoothstep(.51,.81,damp + .32 * (pore - .5));
    float moss = (1. - smoothstep(.003,.012 + .027 * spread + px,d)) * spread * fade;
    base = mix(base, vec3(.048,.078,.026) * (.7 + pore), .85 * moss);
    roughness = mix(roughness, .95, moss);

    vec2 slope = sign(f - .5 * kSlab) * smoothstep(vec2(.002),vec2(.007),d2) *
                 (1. - smoothstep(vec2(.009),vec2(.027),d2));
    slope.x *= sign(uv.x);
    slope = .30 * slope + .035 * (vec2(h1,h2) - .5);
    n = normalize(n + fade * (tbn[0] * slope.x + tbn[1] * slope.y));

    vec2 sc = floor(q / 0.4);
    uint sid = windowHash(uint(int(sc.x) + 31) * 0x9E3779B9u ^ uint(int(sc.y) + 100000) * 0x85ebca6bu);
    if (windowRand(sid, 5u) < 0.05) {
        vec2 c = (sc + 0.2 + 0.6 * vec2(windowRand(sid, 6u), windowRand(sid, 7u))) * 0.4;
        float r = 0.008 + 0.012 * windowRand(sid, 8u);
        float spot = pavingLine(length(q - c), r, px) * fade;
        base = mix(base, base * 0.45, spot);
    }
}
