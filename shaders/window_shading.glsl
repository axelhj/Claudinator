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

// Reflection of the wall across a narrow rear lane. Its local interval
// projects onto the glass as the eye moves, leaving sky at either end.
// Filter the reflected bays sooner than the real ones at grazing angles.
vec3 laneReflection(vec3 outside,vec3 r,vec3 wall,vec3 light) {
    float cosine=dot(r,wall);
    if (cosine<=.01) return outside;
    float t=-vPineCover/cosine;
    float x=vColor.x+t*dot(r.xz,vec2(-wall.z,wall.x));
    float y=vUv.y*4.3+t*r.y;
    float edge=vColor.y-abs(x);
    float blur=.16+.045*t;
    float cover=smoothstep(-blur,blur,edge)*(1.-smoothstep(10.,23.,y));
    float street=1.-smoothstep(-.8,.18,y);
    vec2 grid=vec2(x/3.3,(y-.35)/3.7);
    vec2 span=abs(fract(grid)-.5);
    float pane=(1.-smoothstep(.26,.39,span.x))*(1.-smoothstep(.29,.41,span.y));
    pane=mix(pane,.43,smoothstep(4.,28.,t));
    vec3 surface=mix(vec3(.132,.12,.112),vec3(.043,.061,.084),pane);
    surface*=mix(.53,1.22,smoothstep(-1.,8.,y));
    surface=mix(surface,vec3(.055,.047,.044),street);
    return mix(outside,light*surface,cover*.88);
}

vec3 lobbyGlass(vec3 direct,vec3 r,vec3 geomN,vec3 n,vec3 envSpec,bool proxy) {
    // Keep the same sky and street reflection throughout the lobby fade.
    float horizon=smoothstep(-.19,.25,r.y);
    vec3 tint=mix(vec3(.067,.080,.086),vec3(.16,.218,.268),horizon);
    vec3 light=skyIrradiance(n);
    vec3 reflection=.27*envSpec+tint*light;
    if (vPineCover<0.) reflection=laneReflection(reflection,r,geomN,light);
    vec3 result=.24*direct+reflection;
    if (proxy || vMaterial==kCarGlassMaterial) {
        // Fade the frosted safety band before it becomes subpixel.
        float band=abs(vUv.y-.26);
        float fw=max(fwidth(vUv.y),.0001);
        float frost=(1.-smoothstep(.004,.006+fw,band))*(1.-smoothstep(.003,.018,fw));
        result=mix(result,vec3(.52,.57,.56)*light,.54*frost);
    }
    return result;
}
