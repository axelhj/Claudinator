#include "city_lights.glsl"
// Detailed street panes keep the facade's 30-bit window ID. Vehicle
// glass uses 0/1 and the tower and showroom tags sit above this range.
bool streetPane() {
    return vMaterial == kCarGlassMaterial && vWindowId > 1u && vWindowId < kWindowStrip;
}

float streetVisibility() {
    if (uLobbyWindow.x >= 0. || uLobbyWindow.y <= 0.) return 0.;
    vec2 d=vWorldPos.xz-uLobbyBounds.xy, f=uLobbyWindow.zw;
    vec2 at=abs(vec2(dot(d,vec2(f.y,-f.x)),dot(d,f)));
    // Projecting bay windows extend by up to 75 cm.
    return all(lessThanEqual(at,uLobbyBounds.zw+.76)) ? uLobbyWindow.y : 0.;
}

void shadeWindows(vec3 view, vec3 geomN, bool leaf, inout vec3 base, inout float roughness,
                  inout vec3 f0, inout float metallic, inout float occlusion, inout vec3 n, inout vec3 emissive) {
    // Mirror porchSpill's UV projection. The normal distance supplies the
    // cosine falloff and a small source radius keeps the fixture finite.
    if ((vWindowId >> 24u) == 0x5Du && vMaterial >= 2u && vMaterial <= 9u) {
        vec2 centre = vec2((vWindowId >> 14u) & 1023u, (vWindowId >> 5u) & 511u) / 16. - vec2(16.,8.);
        vec3 delta = vec3(centre - vUv, float(vWindowId & 31u) / 16.);
        float d2 = dot(delta, delta);
        float spill = (1. - smoothstep(1.,3.4,d2)) * delta.z * inversesqrt(d2 + .08) / (d2 + .2);
        emissive = base * vec3(.27,.151,.068) * spill * uDaylight.z;
        return;
    }
    if (vMaterial == kSignMaterial && (vWindowId & 15u) == kShopSign) {
        emissive = base * vec3(.44, .36, .29) * uDaylight.z;
        return;
    }
    bool windowGlass = vMaterial == kGlassMaterial || streetPane();
    if (vWindowId != 0u && (windowGlass || (vWindowId >> 31) != 0u) &&
        vMaterial != kFenceMaterial && vMaterial != kSignMaterial && !leaf) {
                                                                                            
        vec3 dpdu, dpdv;
        uvTangents(vWorldPos, vUv, dpdu, dpdv);
        vec2 metres = max(vec2(length(dpdu), length(dpdv)), vec2(1e-4));
        vec2 uvFootprint = fwidth(vUv);
        vec3 ray = -view;
        vec3 dir = vec3(dot(ray, dpdu) / metres.x, dot(ray, dpdv) / metres.y, -dot(ray, geomN));
        if (windowGlass && (vWindowId >> 31) == 0u && (uDebugOff & 4u) == 0u) {
                                                                                            
                                                                                              
                                                        
            float pane = max(floor(vUv.x - 1e-3), 0.0);
            uint id = vWindowId & ~kWindowStrip;
            uint room = id;
            vec2 span = vec2(0.0);
            if ((vWindowId & kWindowStrip) != 0u) {
                if (pane > 0.0)
                    id = (id & 0xFFF00000u) | ((id ^ windowHash(uint(pane))) & 0x000FFFFFu) | 1u;
                uint tenant = (id >> 20) & 0xFFu;
                float n = windowRand(tenant, 20u) < 0.35
                              ? 64.0
                              : max(round(mix(3.5, 7.0, windowRand(tenant, 21u)) / metres.x), 1.0);
                float k = floor(vUv.x / n);
                room = windowHash(vWindowId ^ uint(k + 1.0));
                span = (vec2(k, k + 1.0) * n - pane) * metres.x;
            }
            float pixelSpan = max(uvFootprint.x, uvFootprint.y);
            emissive = windowLook(id, room, vec2(vUv.x - pane, vUv.y), metres, dir, span, vColor,
                                  pixelSpan, geomN, base, roughness, f0);
            if (streetPane()) {
                // Fade the simulated room as the actual furniture appears.
                float amount=streetVisibility();
                base=mix(base,vec3(.055,.078,.093),amount);
                emissive *= 1.-amount;
            }
            if ((vWindowId & kWindowStrip) != 0u)
                emissive *= bayTransmission((id >> 20) & 255u, vUv.x, uvFootprint.x);
            if ((vWindowId & kWindowStrip) != 0u && (uDebugOff & 2u) == 0u)
                stripMullions(id, vUv, metres, dpdu / metres.x, dpdv / metres.y, geomN, vColor,
                              base, roughness, metallic, f0, occlusion, n, emissive);
        }
        if ((vWindowId >> 31) != 0u && abs(geomN.y) < .3 && (uDebugOff & 8u) == 0u) {                                                   
            uint tenant;
            float lit;
            vec3 tint;
            float cover = paintedWindow(vWindowId, vUv, tenant, tint, lit);
            uint cls = (vWindowId >> 29) & 3u;
            float distanceToWindow = length(uCameraPos - vWorldPos);
            float visibleLight = 1.0 - smoothstep(150000.0, 350000.0, distanceToWindow);
            vec3 gEmit = glassMean(cls, tenant, tint, lit) * visibleLight;
            vec3 gBase = vec3(cls == kGlassHome || cls == kGlassShop ? .09 : .07);
            vec3 gF0 = glassReflectance(cls, tint);
            float gRough = 0.09;
            base = mix(base, gBase, cover);
            roughness = mix(roughness, gRough, cover);
            f0 = mix(f0, gF0, cover);
            metallic *= 1.0 - cover;
            occlusion = mix(occlusion, 1.0, cover);
            n = normalize(mix(n, geomN, cover));
            emissive = gEmit * cover;
        }
    }
}
