                                                                                             
                                                                                             
                                                                                           
                                                                                   

const uint kFenceMaterial = 13u;                                           

float fenceDither() {                               
    return fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
}

bool fenceKeep(uint id, vec2 uv) {
    uint kind = id & 15u;
    if (kind == 0u) return true;
    float h = float((id >> 8) & 4095u) / 100.0;
    float x = uv.x, y = uv.y;
    float pixel = max(fwidth(x), fwidth(y));                     
    if (kind == 1u) {                                                             
        if (pixel > 0.05) return fenceDither() < 0.6;
        float c = abs(fract(x / 0.14) - 0.5) * 0.14;                                    
        bool picket = c < 0.042 && y < h - 1.2 * c;
        return picket || abs(y - 0.2 * h) < 0.035 || abs(y - 0.72 * h) < 0.035;
    }
    if (kind == 2u) return fract(x / 0.15) < 0.96 || pixel > 0.01;                          
    if (kind == 3u) {                                           
        if (pixel > 0.012) return fenceDither() < 0.18;
        vec2 d = abs(fract(vec2(x + y, x - y) / 0.085) - 0.5);
        return max(d.x, d.y) > 0.44;
    }
    if (kind == 4u) {                                                                         
        if (pixel > 0.03) return fenceDither() < 0.25;
        float c = abs(fract(x / 0.12) - 0.5) * 0.12;
        bool bar = c < 0.011 && y < h - 0.02 + 0.06 * (1.0 - c / 0.011) * step(h - 0.06, y);
        return bar || abs(y - 0.1) < 0.02 || abs(y - (h - 0.12)) < 0.02;
    }
                           
    float rails = min(abs(y - 0.3 * h), min(abs(y - 0.62 * h), abs(y - 0.92 * h)));
    if (pixel > 0.05) return fenceDither() < 0.3;
    return rails < 0.06;
}

                                                                                              
                                                                                                
                                  
const int kFenceHoles = 48;                            
uniform vec4 uFenceHoles[2 * kFenceHoles];
uniform int uFenceHoleCount;
const uint kLoosePanel = 0x80000000u;

bool fenceHole(uint id, vec3 p) {
    if ((id & kLoosePanel) != 0u) return false;
    for (int i = 0; i < uFenceHoleCount; ++i) {
        vec3 a = uFenceHoles[2 * i].xyz, b = uFenceHoles[2 * i + 1].xyz;
        vec2 ab = b.xz - a.xz;
        float t = dot(p.xz - a.xz, ab) / max(dot(ab, ab), 1e-6);
        vec2 q = a.xz + ab * clamp(t, 0.0, 1.0);
        float base = mix(a.y, b.y, clamp(t, 0.0, 1.0));
        if (t > 0.0 && t < 1.0 && distance(p.xz, q) < 0.12 && p.y > base - 0.05 &&
            p.y < base + uFenceHoles[2 * i + 1].w + 0.05)
            return true;
    }
    return false;
}
