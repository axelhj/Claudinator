                                                                                         
                                                                                            
                                                                                               
                                                                                                                                                             
                                                                                               
                                                                   

const uint kLeavesMaterial = 16u;                                            
const int kLeafVariants = 4;                                    
const float kShellTile = 8.0;                                             
layout(binding = 9) uniform sampler2DArray uLeaves;                      

uint foliageHash(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
float foliageRand(uint h, uint salt) { return float(foliageHash(h ^ (salt * 0x9e3779b9u))) / 4294967296.0; }
const vec3 kCanopyPigment = vec3(0.32, 0.40, 0.21);
float foliageAlpha = 1.0;
float leafCoverage(float opacity) { foliageAlpha *= clamp(opacity, 0.0, 1.0); return 1.0; }

                                                                                              
                                                                                       
float leafCard(uint seed, vec2 uv, float pixel, float cells, float len, float wide, uint per,
               float cover) {
    vec2 p = uv * 2.0 - 1.0;
    float disc = 1.0 - smoothstep(0.75, 1.0, length(p));
    float far = smoothstep(0.35, 0.7, pixel * cells / len * 0.62);                               
    if (far >= 1.0) return leafCoverage(cover * disc);
                                                                                            
    if (length(p) > 0.88 + 2.0 * len / cells) return 0.0;
    vec2 q = uv * cells, base = floor(q), f = q - base;
    float shade = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
                                                                                         
            vec2 gap = vec2(i == 0 ? 0.0 : (i > 0 ? 1.0 - f.x : f.x), j == 0 ? 0.0 : (j > 0 ? 1.0 - f.y : f.y));
            if (dot(gap, gap) > len * len) continue;
            vec2 c = base + vec2(i, j);
            uint ch = foliageHash(uint(c.x + 64.0) * 131u + uint(c.y + 64.0));
            for (uint k = 0u; k < per; ++k) {
                uint h = foliageHash(seed * 4u + k + ch);
                vec2 centre = c + vec2(foliageRand(h, 1u), foliageRand(h, 2u));
                if (length(centre / cells * 2.0 - 1.0) > 0.88) continue;
                float a = foliageRand(h, 3u) * 6.2831853;
                vec2 d = mat2(cos(a), -sin(a), sin(a), cos(a)) * (q - centre);
                float x = d.x / len;
                if (abs(x) < 1.0 && abs(d.y) < wide * (1.0 - x * x)) {
                    float rib = smoothstep(0.0, 0.04, abs(d.y));                           
                    shade = max(shade, (0.7 + 0.55 * foliageRand(h, 4u)) * (0.85 + 0.15 * rib));
                }
            }
        }
    foliageAlpha *= mix(shade > 0.0 ? 1.0 : 0.0, cover * disc, far);
    return mix(max(shade, 0.01), 1.0, far);
}

                                                                                         
                                                                                        
float leafShell(uint seed, vec2 q, float pixel, float len, float wide, uint per, float cover, float wrap) {
    float far = smoothstep(0.35, 0.7, pixel / len * 0.62);
    if (far >= 1.0) return leafCoverage(cover);
    vec2 base = floor(q), f = q - base;
    float shade = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            vec2 gap = vec2(i == 0 ? 0.0 : (i > 0 ? 1.0 - f.x : f.x), j == 0 ? 0.0 : (j > 0 ? 1.0 - f.y : f.y));
            if (dot(gap, gap) > len * len) continue;
            vec2 c = base + vec2(i, j), cw = mod(c, wrap);                                       
            uint ch = foliageHash(uint(int(cw.x) + 8192) * 131u + uint(int(cw.y) + 8192));
            for (uint k = 0u; k < per; ++k) {
                uint h = foliageHash(seed * 4u + k + ch);
                vec2 centre = c + vec2(foliageRand(h, 1u), foliageRand(h, 2u));
                float a = foliageRand(h, 3u) * 6.2831853;
                vec2 d = mat2(cos(a), -sin(a), sin(a), cos(a)) * (q - centre);
                float x = d.x / len;
                if (abs(x) < 1.0 && abs(d.y) < wide * (1.0 - x * x)) {
                    float rib = smoothstep(0.0, 0.04, abs(d.y));
                    shade = max(shade, (0.7 + 0.55 * foliageRand(h, 4u)) * (0.85 + 0.15 * rib));
                }
            }
        }
    foliageAlpha *= mix(shade > 0.0 ? 1.0 : 0.0, cover, far);
    return mix(max(shade, 0.01), 1.0, far);
}

                                                                                          
                                                         
float frondCard(uint seed,vec2 uv) {
    float s = abs(uv.y - 0.5) * 2.0;                                
    float reach = .07 + .93*pow(max(0.,sin(3.14159 * uv.x)),.68);
    if (s < .047) return .85;
    float along = uv.x*32.-s*(1.86+1.6*uv.x)+.31*sin(uv.x*21.+float(seed));
    float pixel=fwidth(uv.x)*32.;
    float strand = foliageRand(uint(floor(along)+4.),5u);
    if (s > reach*(.75+.25*strand)) return 0.;
    float leaflet = .93 - .34*s;
    if (pixel>1.6) return .66+.39*strand;
    return fract(along)<leaflet ? .57+.69*strand+.1*s : 0.;
}

                                                                                     
float mossCard(uint seed, vec2 uv, float pixel) {
    const float n = 26.0;
    float col = floor(uv.x * n);
    uint h = foliageHash(seed + uint(col) * 977u);
    float len = 0.35 + 0.65 * foliageRand(h, 1u);
    float sway = 0.25 * sin(uv.y * 9.0 + foliageRand(h, 2u) * 6.0);
    float x = abs(fract(uv.x * n + sway) - 0.5);
    if (1.0 - uv.y > len) return 0.0;
    if (pixel * n > 0.7) return 0.8;
    return x < 0.22 ? 0.8 + 0.4 * foliageRand(h, 3u) : 0.0;
}

                                                                                                
float fanCard(uint seed, vec2 uv, float pixel) {
    vec2 q = vec2(uv.x - 0.5, uv.y) * vec2(2.0, 1.0);
    float r = length(q), ang = atan(q.x, q.y);                                 
    if (r > 1.0 || r < 0.05 || abs(ang) > 1.25) return 0.0;
    const float n = 20.0;
    float s = (ang + 1.25) / 2.5 * n;
    if (pixel * n > 1.2) return leafCoverage(0.55);
    float f = fract(s), split = smoothstep(0.65, 1.0, r);
    float keep = 0.82 - 0.25 * split;
    if (f > keep || (split > 0.0 && abs(f - 0.5 * keep) < 0.08 * split)) return 0.0;
    return 0.8 + 0.35 * foliageRand(seed + uint(s), 6u);
}

                                                                                             
                                                                   
float bladesCard(uint seed, vec2 uv, float pixel, bool dense) {
    float n = dense ? 160.0 : 24.0;
    float edge = abs(uv.x * 2.0 - 1.0);
    float dome = 1.0 - (dense ? 0.28 : 0.6) * edge * edge;
    if (pixel * n > 1.5) return 0.8 * leafCoverage(0.68 * (1.0 - uv.y / dome));
    float col = floor(uv.x * n), best = 0.0;
    // Evaluated once into the leaf atlas. Neighbouring blades bend in
    // clusters and fan out, with sufficient room to cross several roots.
    int radius = dense ? 7 : 1;
    for (int k = -radius; k <= radius; ++k) {
        float c = col + float(k);
        uint h = foliageHash(seed * 31u + uint(c + 32.0));
        if (dense && foliageRand(h, 5u) < 0.10) continue;
        float height = mix(dense ? 0.29 : 0.45, 1.0, foliageRand(h, 1u)) * dome;
        float lean = (foliageRand(h, 2u) - 0.5) * 2.0;
        float stem = .38;
        if (dense) {
            uint tuft = foliageHash(seed + uint(c+32.)/9u);
            height *= .69+.31*foliageRand(tuft,1u);
            lean = 4.7*lean+4.4*(foliageRand(tuft,2u)-.5);
            stem *= .72+.56*foliageRand(h,6u);
        }
        float y = uv.y / height;
        if (y > 1.0) continue;
        float bend = dense ? y*(.34+.66*y) : y*y;
        float x = uv.x * n - (c + 0.5 + (foliageRand(h, 3u) - 0.5) * 0.6) - lean * bend;
        float width = dense ? stem*(1.-y*y) : .42 * (1. - y);
        float light = dense ? .47+.75*y : .55+.45*y;
        if (abs(x) < width) best = max(best, (.75+.4*foliageRand(h,4u))*light);
    }
    return best;
}

                                                                                                
                                                                               
float bakedLeaf(int layer, vec2 t, float far, float cover, float disc) {

    vec2 s = texture(uLeaves, vec3(t, float(layer))).rg;
    float threshold = mix(0.5, max(0.08, cover * 0.4), far);
    float coverage = s.g * disc;
    foliageAlpha *= mix(coverage > threshold ? 1.0 : 0.0, coverage, far);
    return 1.5 * s.r / max(s.g, 1e-3);
}

                                                                               
float bakedCard(int kind, uint seed, vec2 uv, float pixel, float cells, float len, float cover) {
    if ((seed & 4u) != 0u) uv.x = 1.0 - uv.x;
    if ((seed & 8u) != 0u) uv.y = 1.0 - uv.y;
    float far = smoothstep(0.35, 0.7, pixel * cells / len * 0.62);
    float disc = 1.0 - smoothstep(0.75, 1.0, length(uv * 2.0 - 1.0));
    return bakedLeaf(2 + kind * kLeafVariants + int(seed & 3u), uv, far, cover, disc);
}

                                                             
float bakedShell(int layer, uint seed, vec2 uv, float pixel, float len, float cover) {
    vec2 shift = vec2(foliageRand(seed, 7u), foliageRand(seed, 8u)) * kShellTile;
    float far = smoothstep(0.35, 0.7, pixel / len * 0.62);
    return bakedLeaf(layer, (uv + shift) / kShellTile, far, cover, 1.0);
}

// The inside of a crown uses folded leaves and twigs. Peel back the
// enclosing shell first, then its sprays at the eye. Use the baked leaf
// shading for a stable ragged edge, shared by the depth and colour passes.
bool insideCrownCard(uint id, vec3 delta, float shade) {
    uint kind=id & 15u;
    bool shell=kind==9u || kind==10u;
    if (!shell && kind!=12u && kind!=3u) return false;
    float d2=dot(delta,delta);
    if (d2>25.) return false;
    float edge=clamp(shade-.48,0.,1.);
    float radius=shell ? mix(4.7,2.4,edge) : mix(2.8,.85,edge);
    return d2<radius*radius;
}

// Leaf backs are thin, pigmented surfaces. The normal of a two-sided
// spray can point away from the viewer even when viewed square on.
// Limit the white reflection and transmit a little colour near the sun.
bool canopyLeaf(uint id) {
    uint kind=id & 15u;
    return kind!=4u && kind!=5u && kind!=11u;
}
vec3 canopyHighlight(vec3 spec,vec3 base,float alignment) {
    float beam=smoothstep(.991,.9998,alignment);
    return min(.18*spec,base*.045)+base*vec3(.18,.15,.08)*beam;
}

float foliageLeaf(uint id, vec2 uv) {
    uint kind = id & 15u, seed = id >> 8;
    if (kind == 0u) return 1.0;
    float pixel = max(fwidth(uv.x), fwidth(uv.y));                                               
    if (kind == 12u) {
        vec2 leaf = texture(uLeaves,vec3(uv,30.+float(seed&1u))).rg;
        // An edge-on twig can collapse to the average mip, even at the
        // four corners. Preserve its tapered outline at every footprint.
        vec2 q=uv*2.-1.;
        float outline=1.-smoothstep(.71,1.,dot(q,q));
        foliageAlpha *= smoothstep(.18,.58,leaf.g*outline);
        return 1.5*leaf.r/max(leaf.g,.001);
    }
    if (kind == 1u) return bakedCard(0, seed, uv, pixel, 7.0, 0.62, 0.74);
    if (kind == 2u) return frondCard(seed,uv);
    if (kind == 3u) {
        float reach = .08+.92*sin(3.14159*uv.x);
        vec2 blade = texture(uLeaves,vec3(uv,6.+float(seed&3u))).rg;
        float edge = 1.-smoothstep(.68*reach,reach,abs(2.*uv.y-1.));
        foliageAlpha *= smoothstep(.23,.71,blade.g*edge);
        return 1.5*blade.r/max(blade.g,.001);
    }
    if (kind == 4u || kind == 11u) {
        if ((seed & 4u) != 0u) uv.x = 1.0 - uv.x;
        vec3 layer = vec3(uv, float(2 + (kind == 11u ? 6 : 4) * kLeafVariants + int(seed & 3u)));
        // A short tuft spans many more pixels across than up. Filtering
        // by the height alone merges all the strands into a solid band.
        vec2 dx = dFdx(uv), dy = dFdy(uv);
        float stretch = min(1., 1.6*length(vec2(dx.x,dy.x))/max(1e-6,length(vec2(dx.y,dy.y))));
        vec2 scale = vec2(1., kind == 11u ? stretch : 1.);
        vec2 blade = textureGrad(uLeaves, layer, dx*scale, dy*scale).rg;
        float feather = kind == 11u ? .14 : (id & 32u) != 0u ? .08 : 0.;
        float ends = feather > 0. ? smoothstep(0., feather, min(uv.x,1.-uv.x)) : 1.;
        foliageAlpha *= smoothstep(0.12, 0.55, ends * blade.g);
        return 1.5 * blade.r / max(blade.g, 1e-3);
    }
    if (kind == 5u) {
        vec2 strand = texture(uLeaves, vec3(uv, float(2 + 5 * kLeafVariants + int(seed & 3u)))).rg;
        float cutoff = mix(0.5, 0.36, smoothstep(0.008, 0.05, pixel));
        return strand.g >= cutoff ? 1.5 * strand.r / max(strand.g, 0.001) : 0.0;
    }
    if (kind == 6u) return bakedCard(2, seed, uv, pixel, 10.0, 0.55, 0.7);
    if (kind == 7u) return bakedCard(3, seed, uv, pixel, 5.0, 0.4, 0.5);               
    if (kind == 8u) return fanCard(seed, uv, pixel);
    if (kind == 9u) return bakedShell(0, seed, uv, pixel, 0.62, 0.68);
    if (kind == 10u) return bakedShell(1, seed, uv, pixel, 0.95, 0.68);
    return 1.0;
}

                                                                                          
                                                                                            
                                                                                   
bool foliageShadowKeep(uint id, vec2 uv) {
    uint kind = id & 15u, seed = id >> 8;
    if (kind == 9u || kind == 10u) {                                        
        vec2 c = floor(uv);
        uint h = foliageHash(seed * 4u + foliageHash(uint(int(c.x) + 8192) * 131u + uint(int(c.y) + 8192)));
        vec2 centre = c + 0.25 + 0.5 * vec2(foliageRand(h, 1u), foliageRand(h, 2u));
        return length(uv - centre) < 0.4 + 0.15 * foliageRand(h, 3u);
    }
    if (kind != 1u && kind != 3u && kind != 6u && kind != 7u) return foliageLeaf(id, uv) > 0.0;
    vec2 p = uv * 2.0 - 1.0;
    if (dot(p, p) > 0.9) return false;
    float cells = kind == 6u ? 7.0 : 5.0;
    vec2 q = uv * cells, c = floor(q);
    uint h = foliageHash(seed * 4u + foliageHash(uint(c.x + 64.0) * 131u + uint(c.y + 64.0)));
    vec2 centre = c + 0.25 + 0.5 * vec2(foliageRand(h, 1u), foliageRand(h, 2u));
    return length(q - centre) < 0.42 + 0.2 * foliageRand(h, 3u);
}
