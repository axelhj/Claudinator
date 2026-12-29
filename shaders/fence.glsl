                                                                                             
                                                                                             
                                                                                           
                                                                                   

const uint kFenceMaterial = 13u;                                           

float fenceOpacity(uint id, vec2 uv) {
    uint kind = id & 15u;
    if (kind == 0u) return 1.0;
    float h = float((id >> 8) & 4095u) / 100.0;
    float x = uv.x, y = uv.y;
    float pixel = max(fwidth(x), fwidth(y));                     
    if (kind == 1u) {                                                             
        if (pixel > 0.05) return 0.6;
        float c = abs(fract(x / 0.14) - 0.5) * 0.14;                                    
        bool picket = c < 0.042 && y < h - 1.2 * c;
        return picket || abs(y - 0.2 * h) < 0.035 || abs(y - 0.72 * h) < 0.035 ? 1.0 : 0.0;
    }
    if (kind == 2u) return fract(x / 0.15) < 0.96 || pixel > 0.01 ? 1.0 : 0.0;
    if (kind == 3u) {                                           
        if (pixel > 0.012) return 0.18;
        vec2 d = abs(fract(vec2(x + y, x - y) / 0.085) - 0.5);
        return max(d.x, d.y) > 0.44 ? 1.0 : 0.0;
    }
    if (kind == 4u) {                                                                         
        if (pixel > 0.03) return 0.25;
        float c = abs(fract(x / 0.12) - 0.5) * 0.12;
        bool bar = c < 0.011 && y < h - 0.02 + 0.06 * (1.0 - c / 0.011) * step(h - 0.06, y);
        return bar || abs(y - 0.1) < 0.02 || abs(y - (h - 0.12)) < 0.02 ? 1.0 : 0.0;
    }
                           
    float rails = min(abs(y - 0.3 * h), min(abs(y - 0.62 * h), abs(y - 0.92 * h)));
    if (pixel > 0.05) return 0.3;
    return rails < 0.06 ? 1.0 : 0.0;
}

                                                                                              
                                                                                                
                                  
const uint kLoosePanel = 0x80000000u;

bool fenceHole(uint id, vec3 p) {
    if ((id & kLoosePanel) != 0u) return false;
    for (int i = 0; i < uFenceHoleCount; ++i) {
        vec3 a = uFenceHoles[2 * i].xyz, b = uFenceHoles[2 * i + 1].xyz;
        vec2 ab = b.xz - a.xz;
        float t = dot(p.xz - a.xz, ab) / max(dot(ab, ab), 1e-6);
        vec2 q = a.xz + ab * clamp(t, 0.0, 1.0);
        float base = mix(a.y, b.y, clamp(t, 0.0, 1.0));
        // The frame wraps the endpoints and barbed wires extend above the panel.
        bool frame = (id & 15u) == 0u;
        if ((frame || (t > 0.0 && t < 1.0)) && distance(p.xz, q) < (frame ? 0.17 : 0.27) &&
            p.y > base - (frame ? 1.0 : 0.05) &&
            p.y < base + uFenceHoles[2 * i + 1].w + (frame ? 0.43 : 0.05))
            return true;
    }
    return false;
}
