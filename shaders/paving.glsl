                                                                                                
                                                                                                 
                                                                                             
                                                                                               
                        
                                                           
const uint kPavingMaterial = 25u, kKerbMaterial = 26u;                        
const float kKerbTop = 0.16, kSlab = 1.5;                    

                                                                                            
float pavingLine(float d, float w, float px) {
    return 1.0 - smoothstep(w - px, w + px, d);
}

vec4 pavingSample(vec2 uv, vec2 offset, uint layer) {
    vec2 g1 = dFdx(uv) / kMaterialTile, g2 = dFdy(uv) / kMaterialTile;
    return textureGrad(uAlbedo, vec3((uv + offset) / kMaterialTile, float(layer)), g1, g2);
}

                                                       
float kerbJoints(float along, float px) {
    float d = abs(fract(along + 0.5) - 0.5);
    return pavingLine(d, 0.004, px) * (1.0 - smoothstep(0.01, 0.04, px));
}

void paving(vec2 uv, vec3 geomN, vec3 worldPos, inout vec3 base, inout float roughness,
            inout float occlusion, inout vec3 n) {
    vec2 fw = fwidth(uv);
    float px = max(max(fw.x, fw.y), 1e-4);                       
    float fade = 1.0 - smoothstep(0.02, 0.1, px);                     
    float x = abs(uv.x);
    if (x < kKerbTop) {                                                                
        base = pavingSample(uv.yx, vec2(0.0), kKerbMaterial).rgb;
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
                                                             
    vec4 a = pavingSample(uv, vec2(h0, h1) * 37.0, kPavingMaterial);
    base = a.rgb * (0.84 + 0.26 * h2) * mix(vec3(1.0), vec3(1.03, 1.0, 0.95), h3);
    roughness = a.a;
    if (h0 > 0.95) base *= 1.12, roughness = 0.78;                 
    else if (h0 < 0.06) base *= 0.82;                        
                                                                                               
                                                                                       
    vec2 f = (q / kSlab - cell) * kSlab, d2 = min(f, kSlab - f), fw2 = max(fw, vec2(1e-4));
    vec2 fade2 = 1.0 - smoothstep(vec2(0.03), vec2(0.15), fw2);
    float joint = max(pavingLine(d2.x, 0.007, fw2.x) * fade2.x, pavingLine(d2.y, 0.007, fw2.y) * fade2.y);
    float d = min(d2.x, d2.y);
    float fringe = (1.0 - smoothstep(0.0, 0.06, d)) * max(fade2.x, fade2.y);
    base *= (1.0 - 0.6 * joint) * (1.0 - 0.1 * fringe);
    occlusion *= 1.0 - 0.45 * joint;
                                                                 
    if (windowRand(id, 9u) < 0.3) {
        float tuft = smoothstep(0.45, 0.75, fract(sin(dot(floor(q * 6.0), vec2(12.9898, 78.233))) * 43758.5453));
        float grass = max(pavingLine(d2.x, 0.018, fw2.x) * fade2.x, pavingLine(d2.y, 0.018, fw2.y) * fade2.y) * tuft;
        base = mix(base, vec3(0.07, 0.1, 0.035), grass);
        roughness = mix(roughness, 0.95, grass);
    }
                                         
    mat3 tbn = cotangentFrame(geomN, worldPos, uv);
    n = normalize(n + 0.035 * fade * (tbn[0] * (h1 - 0.5) + tbn[1] * (h2 - 0.5)));
                                                        
    vec2 sc = floor(q / 0.4);
    uint sid = windowHash(uint(int(sc.x) + 31) * 0x9E3779B9u ^ uint(int(sc.y) + 100000) * 0x85ebca6bu);
    if (windowRand(sid, 5u) < 0.05) {
        vec2 c = (sc + 0.2 + 0.6 * vec2(windowRand(sid, 6u), windowRand(sid, 7u))) * 0.4;
        float r = 0.008 + 0.012 * windowRand(sid, 8u);
        float spot = pavingLine(length(q - c), r, px) * fade;
        base = mix(base, base * 0.45, spot);
    }
}
