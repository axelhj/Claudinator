#include "draw.glsl"
#include "common.glsl"
#include "window.glsl"
#include "fence.glsl"
#include "foliage.glsl"
#include "impostor.glsl"
#include "lod_fade.glsl"
#include "sign.glsl"
const uint kCarPaintMaterial = 19u;
const uint kCorrugatedMaterial = 7u;
const uint kLampMaterial = 28u, kCarGlassMaterial = 29u;
const uint kCropMaterial = 15u;
const uint kSkinMaterial = 21u;
const uint kClothMaterial = 22u, kPlaidMaterial = 24u;
const uint kHairStrand = 1u << 30;
const float kLampGlow = 2.5;
#include "clouds.glsl"
layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) in vec3 vColor;
layout(location = 4) flat in uint vMaterial;
layout(location = 5) flat in uint vWindowId;
layout(location = 6) flat in float vFade;
layout(location = 7) flat in int vMiddlePhase;
layout(binding = 2) uniform samplerCube uEnvMap;
layout(binding = 3) uniform sampler2DArray uAlbedo;
layout(binding = 4) uniform sampler2DArray uDetail;
const float kEnvMaxLod = 6.0;
#ifdef PBR_VULKAN_CASCADES
layout(binding = 1) uniform sampler2DShadow uShadowMap;
layout(binding = 16) uniform sampler2DShadow uShadowMapFar;
layout(binding = 15) uniform sampler2D uShadowOpacity;
layout(binding = 17) uniform sampler2D uShadowOpacityFar;
#else
layout(binding = 1) uniform sampler2DArrayShadow uShadowMap;
#endif
#ifndef PBR_VULKAN_CASCADES
layout(binding = 15) uniform sampler2DArray uShadowOpacity;
#endif
layout(location = 0) out vec4 oColor;
float sampleCascade(int i, vec3 pos, vec3 n) {
    vec3 p = (uShadowMatrix[i] * vec4(pos + n * (1.5 * uShadowTexel[i] + uShadowSlack), 1.0)).xyz;
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0).xy);
    float lit = 0.0;
    for (int y = -1; y <= 1; y += 2)
        for (int x = -1; x <= 1; x += 2) {
            vec2 uv = p.xy + vec2(x, y) * (0.75 * texel);
#ifdef PBR_VULKAN_CASCADES
            if (any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1))) || p.z <= 0.0 || p.z >= 1.0)
                lit += 1.0;
            else {
                float stored = i == 0 ? texture(uShadowMap, vec3(uv, p.z)) :
                                        texture(uShadowMapFar, vec3(uv, p.z));
                float opacity = i == 0 ? texture(uShadowOpacity, uv).r :
                                         texture(uShadowOpacityFar, uv).r;
                lit += mix(1.0, stored, opacity);
            }
#else
            float opacity = texture(uShadowOpacity, vec3(uv, float(i))).r;
            lit += mix(1.0, texture(uShadowMap, vec4(uv, float(i), p.z)), opacity);
#endif
        }
    return lit * 0.25;
}
float sunShadow(vec3 pos, vec3 n) {
    float depth = dot(pos - uCameraPos, uCameraForward);
    for (int i = 0; i < kCascades; ++i) {
        float far = uShadowFar[i];
        if (depth > far) continue;
        float band = 0.15 * far;
        float s = sampleCascade(i, pos, n);
        float t = smoothstep(far - band, far, depth);
        if (t <= 0.0) return s;
        float next = i + 1 < kCascades ? sampleCascade(i + 1, pos, n) : 1.0;
        return mix(s, next, t);
    }
    return 1.0;
}
#include "lighting.glsl"
mat3 cotangentFrame(vec3 n, vec3 p, vec2 uv) {
    vec3 dp1 = dFdx(p), dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, n), dp1perp = cross(n, dp1);
    vec3 t = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 b = dp2perp * duv1.y + dp1perp * duv2.y;
    float invMax = inversesqrt(max(max(dot(t, t), dot(b, b)), 1e-30));
    return mat3(t * invMax, b * invMax, n);
}
#include "terrain.glsl"
#include "alpha.glsl"
void uvTangents(vec3 p, vec2 uv, out vec3 dpdu, out vec3 dpdv) {
    vec3 dp1 = dFdx(p), dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    float det = duv1.x * duv2.y - duv2.x * duv1.y;
    float inv = abs(det) > 1e-14 ? 1.0 / det : 0.0;
    dpdu = (dp1 * duv2.y - dp2 * duv1.y) * inv;
    dpdv = (dp2 * duv1.x - dp1 * duv2.x) * inv;
}
vec3 weave(vec3 n, vec3 p, vec2 uv) {
    const float kThreads = 320.0;
    vec2 q = uv * kThreads, w = fwidth(q);
    float fade = 1.0 - smoothstep(0.3, 0.8, max(w.x, w.y));
    vec3 dpdu, dpdv;
    uvTangents(p, uv, dpdu, dpdv);
    vec3 tu = dpdu - n * dot(dpdu, n), tv = dpdv - n * dot(dpdv, n);
    if (fade <= 0.0 || dot(tu, tu) < 1e-12 || dot(tv, tv) < 1e-12) return n;
    vec2 c = floor(q), f = fract(q);
    bool warp = mod(c.x + c.y, 2.0) < 1.0;
    float gu = warp ? cos(PI * f.x) : 0.0, gv = warp ? 0.0 : cos(PI * f.y);
    return normalize(n - 0.35 * fade * (gu * normalize(tu) + gv * normalize(tv)));
}
#include "paving.glsl"
#include "asphalt.glsl"
void stripMullions(uint id, vec2 uv, vec2 metres, vec3 t, vec3 b, vec3 geomN, vec3 tint,
                   inout vec3 base, inout float roughness, inout float metallic, inout vec3 f0,
                   inout float occlusion, inout vec3 n, inout vec3 emissive) {
    const float hw = 0.035;
    const float groove = 0.06;
    vec2 fw = fwidth(uv) * metres + 1e-4;
    float sx = (uv.x - round(uv.x)) * metres.x;
    float y = uv.y * metres.y;
    float sy = y < 0.5 * metres.y ? y : y - metres.y;
    float transom = metres.y - 0.75;
    bool curtain = ((id >> 28) & 3u) == kGlassCurtain;
    if (curtain && abs(y - transom) < abs(sy)) sy = y - transom;
    vec2 d = abs(vec2(sx, sy));
    vec2 m = clamp((min(d + 0.5 * fw, vec2(hw)) - max(d - 0.5 * fw, vec2(-hw))) / fw, 0.0, 1.0);
    vec2 bars = vec2(1.0, curtain ? 2.0 : 1.0);
    vec2 meanBar = 2.0 * hw * bars / metres;
    vec2 meanGroove = 2.0 * groove * bars / metres;
    vec2 far = smoothstep(0.15, 0.5, fw / metres);
    m = mix(m, meanBar, far);
    float mask = 1.0 - (1.0 - m.x) * (1.0 - m.y);
    float grooveDark = 0.45 * (1.0 - smoothstep(hw, hw + groove, min(d.x, d.y)));
    grooveDark = mix(grooveDark, 0.45 * 0.5 * (meanGroove.x + meanGroove.y),
                     smoothstep(0.5 * groove, 2.0 * groove, max(fw.x, fw.y)));
    occlusion *= 1.0 - grooveDark;
    if (mask <= 0.0) return;
    float relief = 1.0 - max(far.x, far.y);
    vec3 profile = m.x >= m.y ? t * clamp(sx / hw, -1.0, 1.0) : b * clamp(sy / hw, -1.0, 1.0);
    bool bronze = windowRand(floatBitsToUint(dot(tint, vec3(1.0, 3.0, 7.0))), 22u) < 0.35;
    vec3 metal = bronze ? vec3(0.16, 0.13, 0.1) : vec3(0.6, 0.61, 0.63);
    base = mix(base, metal, mask);
    f0 = mix(f0, metal, mask);
    metallic = mix(metallic, 1.0, mask);
    roughness = mix(roughness, 0.35, mask);
    occlusion = mix(occlusion, 1.0, mask);
    n = normalize(mix(n, normalize(geomN + 0.8 * relief * profile), mask));
    emissive *= 1.0 - mask;
}
#include "indoor.glsl"
#include "bark.glsl"
#include "window_shading.glsl"
#include "pbr_coverage.glsl"
vec3 headlightGlow(vec3 normal, vec3 albedo) {
    if (uDaylight.z < 0.01) return vec3(0.0);
    float amount = 0.0;
    for (int i = 0; i < uHeadlightCars; ++i) {
        vec3 delta = vWorldPos - uHeadlightPosition[i].xyz;
        if (dot(delta, delta) > 6400.0) continue;
        vec3 forward = normalize(uHeadlightDirection[i].xyz + vec3(0.0, -0.035, 0.0));
        vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), forward));
        for (int side = -1; side <= 1; side += 2) {
            vec3 ray = delta - right * (float(side) * uHeadlightPosition[i].w);
            float d = max(length(ray), 0.2);
            ray /= d;
            float cone = smoothstep(0.94, 0.99, dot(ray, forward));
            float incidence = clamp(dot(normal, -ray) * 2.0, 0.0, 1.0);
            float falloff = (1.0 - smoothstep(50.0, 80.0, d)) / (1.0 + d * d / 380.0);
            amount += cone * incidence * falloff * 7.5;
        }
    }
    return albedo * amount * uDaylight.z * vec3(1.0, 0.91, 0.74);
}
void shadeMain() {
    if ((uGroundOnly && vMaterial != kGroundMaterial) || (uSkipGround && vMaterial == kGroundMaterial)) discard;
#ifndef EARLY_DEPTH
    if (vMaterial == kCarGlassMaterial) fragmentAlpha *= 0.5;
    for (int i = 0; i < uOpeningCount; ++i) {
        vec4 hole = uOpenings[2*i], plane = uOpenings[2*i+1];
        vec3 p = vWorldPos - hole.xyz;
        if (p.y >= -0.02 && p.y < plane.z && abs(dot(p.xz, vec2(plane.y, -plane.x))) < hole.w &&
            abs(dot(p.xz, plane.xy)) < plane.w) discard;
    }
    if (vWindowId == 0x7FFFE130u) {
#ifdef PBR_ALPHA_TARGET
        discard;
#endif
        oColor = vec4(indoorLook(vMaterial, vColor, normalize(vNormal), vWorldPos, vUv), 1.0);
        return;
    }
#endif
    applyCoverage();
    if (vMaterial == kCarGlassMaterial && uCabinGlass) fragmentPhase = kCabinGlassPhase;
    if (vMaterial == kFenceMaterial) {
        if (fenceHole(vWindowId, vWorldPos)) discard;
        fragmentAlpha *= fenceOpacity(vWindowId, vUv);
    }
    bool impostor = vMaterial == kImpostorMaterial;
    vec4 impostorAlbedo = vec4(0.0);
    if (impostor) {
        vec3 ray = uCameraPos - vWorldPos;
        fragmentAlpha *= (1.0 - treeCanopyBlend(length(ray))) * impostorOpacity(vWindowId, normalize(ray));
        fragmentPhase += int(vWindowId & 1u);
        if (!impostorKeep(vWindowId, vUv, impostorAlbedo)) discard;
    }
    alphaPartition();
    bool leaf = vMaterial == kLeavesMaterial;
    bool moss = leaf && (vWindowId & 15u) == 5u;
    vec2 leafUv = vUv;
    if (leaf && (vWindowId & 15u) == 11u) {
        float phase = float((vWindowId >> 8u) & 255u) + leafUv.x * 17.0;
        float breeze = sin(uCloudTime * 1.7 + phase) + 0.32 * sin(uCloudTime * 2.3 + leafUv.x * 81.0 + phase);
        leafUv.x = clamp(leafUv.x + 0.006 * leafUv.y * leafUv.y * breeze, 0.0, 1.0);
    }
    float leafShade = leaf ? foliageLeaf(vWindowId, leafUv) : 1.0;
    if (leafShade <= 0.0) discard;
    // Leaves are opaque cutouts, not translucent layers of green mist.
    if (leaf && foliageAlpha < 0.5) discard;
    if (leaf && uMidTree) {
        // Approximate canopy contrast; brightness is established by the cheap material below.
        leafShade = clamp(0.85 + (leafShade - 0.85) * 1.25, 0.4, 1.4);
    }
    if (leaf && (vWindowId & 32u) != 0u) leafShade = max(leafShade, 1.15);
#ifdef DEPTH_ONLY
    oColor = vec4(0.0);
    return;
#endif
    float cloud = surfaceCloudShadow(vWorldPos);
    if (uMidTree) {
        vec3 pigment = moss ? vec3(0.61) : leaf ? kCanopyPigment : vec3(0.24, 0.18, 0.12);
        vec3 colour = vColor * pigment * leafShade * mix(1.0, cloud, 0.50);
        vec3 ray = vWorldPos - uCameraPos;
        float fog = fogAmount(uCameraPos, vWorldPos);
        oColor = vec4(nightLight(fog > 0.0 ? mix(colour, fogRadiance(normalize(ray), length(ray)), fog) : colour), 1.0);
        return;
    }
    vec3 geomN = normalize(vNormal);
    if (!gl_FrontFacing && vMaterial != kLeavesMaterial) geomN = -geomN;
    vec3 v = normalize(uCameraPos - vWorldPos);
    if (impostor) {
        // The atlas stores approximate canopy shade; filtered edge normals must not dim it again.
        vec3 colour = vColor * impostorAlbedo.rgb * mix(1.0, cloud, 0.50);
        float distanceToCamera = length(uCameraPos - vWorldPos);
        float fog = fogAmount(uCameraPos, vWorldPos);
        oColor = vec4(nightLight(fog > 0.0 ? mix(colour, fogRadiance(-v, distanceToCamera), fog) : colour), 1.0);
        return;
    }
    if (vMaterial == 33u) {
        vec2 p = vWorldPos.xz + uRenderOrigin;
        float fp = max(length(dFdx(p)), length(dFdy(p)));
        float ripples = 1.0 - smoothstep(0.25, 2.2, fp);
        float river = step(0.5, vUv.y);
        vec2 flow = vNormal.xz * (2.1 * river);
        vec2 q = p - flow * uCloudTime;
        vec2 warp = vec2(terrainNoise(p / 23.0, fp / 23.0),
                         terrainNoise(p / 31.0 + 19.0, fp / 31.0)) - 0.5;
        float a = terrainNoise(q / 2.4 + 1.4 * warp + vec2(0.04, 0.13) * uCloudTime, fp / 2.4) - 0.5;
        float b = terrainNoise(vec2(q.y, -q.x) / 3.8 - warp + vec2(-0.09, 0.05) * uCloudTime, fp / 3.8) - 0.5;
        vec3 n = normalize(vec3(0.11 * a * ripples, 1.0, 0.14 * b * ripples));
        float fresnel = 0.023 + 0.977 * pow(1.0 - max(dot(n, v), 0.0), 5.0);
        vec3 shallow = river > 0.5 ? vec3(0.12, 0.24, 0.19) : vec3(0.085, 0.23, 0.19), deep = vec3(0.019, 0.078, 0.105);
        float path = vUv.x / max(0.38, dot(n, v));
        vec3 bed = shallow * mix(0.86, 1.14, terrainNoise(p / 1.8, fp / 1.8));
        vec3 body = river > 0.5 ? mix(deep, bed, exp(-1.2 * path)) : mix(shallow, deep, smoothstep(0.0, 12.0, vUv.x));
        vec3 reflected = textureLod(uEnvMap, reflect(-v, n), mix(1.5, 0.6, ripples)).rgb;
        vec3 water = mix(body, reflected, fresnel);
        float fog = fogAmount(uCameraPos, vWorldPos);
        oColor = vec4(nightLight(mix(water, fogRadiance(-v, length(uCameraPos - vWorldPos)), fog)), 1.0);
        return;
    }
    vec3 base, n;
    float roughness, occlusion, metallic = 0.0;
    if (vMaterial == kGroundMaterial) {
        TerrainSurface t = terrainSurface(vWorldPos, geomN, vUv, vColor, uFarMask.z);
        base = t.albedo;
        roughness = clamp(t.roughness, 0.04, 1.0);
        occlusion = t.occlusion;
        n = t.n;
    } else {
        vec3 tc = vec3(vUv / kMaterialTile, float(vMaterial));
        vec4 albedoRough = texture(uAlbedo, tc);
        vec4 detail = texture(uDetail, tc);
        vec3 tn = vec3(detail.xy * 2.0 - 1.0, 0.0);
        tn.z = sqrt(max(1.0 - dot(tn.xy, tn.xy), 0.0));
        n = normalize(cotangentFrame(geomN, vWorldPos, vUv) * tn);
        roughness = clamp(albedoRough.a, 0.04, 1.0);
        metallic = detail.a;
        occlusion = detail.b;
        base = vColor * albedoRough.rgb * leafShade;
        if (moss) base = vColor * leafShade;
        if (vMaterial == 17u) barkLook(vWindowId, vUv, vWorldPos, geomN, base, n, occlusion);
        if (leaf && (vWindowId & 15u) == 7u) base = vColor * leafShade;
        if (vMaterial == kCropMaterial) {
            float plant = clamp((albedoRough.g - 0.33) / 0.62, 0.0, 1.0);
            base = mix(vec3(0.15, 0.115, 0.08) * (albedoRough.r / 0.42), vColor * albedoRough.rgb, plant);
            vec3 rowDir = dFdy(vWorldPos) * dFdx(vUv).x - dFdx(vWorldPos) * dFdy(vUv).x;
            rowDir.y = 0.0;
            vec3 across = dot(rowDir, rowDir) > 1e-12 ? normalize(cross(rowDir, vec3(0.0, 1.0, 0.0))) : vec3(1.0, 0.0, 0.0);
            float graze = abs(dot(v, across)) / max(v.y, 0.02);
            float cover = smoothstep(0.0, 1.0, 0.45 * graze) * 0.85 + 0.15 * smoothstep(0.1, 0.02, v.y);
            float dist = length(uCameraPos - vWorldPos);
            cover *= smoothstep(15.0, 40.0, dist);
            cover = max(cover, 0.85 * smoothstep(40.0, 100.0, dist));
            float growth = terrainNoise((vWorldPos.xz + uRenderOrigin) / 11.0);
            float tone = mix(0.73, 1.02, growth) * mix(0.85, 1.0, max(dot(geomN, kSunDir), 0.0));
            base = mix(base, vColor * tone, cover);
            occlusion = mix(occlusion, 0.85, cover);
            n = normalize(mix(n, geomN, cover));
        }
    }
    if (vMaterial == kPavingMaterial) paving(vUv, geomN, vWorldPos, base, roughness, occlusion, n);
    else if (vMaterial == kAsphaltMaterial) {
        asphalt(vUv, base, roughness, occlusion, metallic);
        if (uFarTileLevel >= 0 && vWindowId != 0u) farRoadPaint(vUv, vWindowId, base);
    }
    else if (vMaterial == kKerbMaterial) base *= 1.0 - 0.6 * kerbJoints(vUv.x, max(fwidth(vUv.x), 1e-4));
    else if (vMaterial == kDirtTrackMaterial) dirtFinish(vWorldPos.xz + uRenderOrigin, vColor, base, roughness);
    else if (vMaterial == kSignMaterial) base = signAlbedo(vWindowId, vUv, vColor);
    bool paint = vMaterial == kCarPaintMaterial;
    if (paint) roughness = 0.42, metallic = 0.12;
    vec3 f0 = mix(vec3(0.04), base, metallic);
    vec3 emissive = vec3(0.0);
    if (uDaylight.z > .001 && uFarMask.z >= 2 && vMaterial == kGroundMaterial) emissive = distantCityGlow(vWorldPos);
    if (vMaterial != kAsphaltMaterial) shadeWindows(v, geomN, leaf, base, roughness, f0, metallic, occlusion, n, emissive);
    bool skin = vMaterial == kSkinMaterial;
    bool fabric = vMaterial >= kClothMaterial && vMaterial <= kPlaidMaterial;
    bool hair = fabric && (vWindowId & kHairStrand) != 0u;
    vec3 strand = vec3(0.0);
    if (hair) {
        float k = vUv.x * 9.0, id = floor(k);
        float fibre = fract(sin(id * 12.9898 + floor(vUv.y * 0.0) + float(vWindowId & 1023u)) * 43758.5453);
        float edge = sin(3.14159 * clamp(vUv.x, 0.0, 1.0));
        base = vColor * (0.55 + 0.3 * edge) * (0.8 + 0.4 * fibre) * (0.9 + 0.1 * smoothstep(0.0, 0.03, vUv.y));
        roughness = 0.9, metallic = 0.0, f0 = vec3(0.03), occlusion *= 0.7 + 0.3 * edge;
        vec3 dp1 = dFdx(vWorldPos), dp2 = dFdy(vWorldPos);
        vec2 du1 = dFdx(vUv), du2 = dFdy(vUv);
        strand = dp2 * du1.x - dp1 * du2.x;
        strand = dot(strand, strand) > 1e-20 ? normalize(strand) : normalize(cross(n, vec3(0.0, 1.0, 0.0)) + 1e-4);
    }
    if (fabric && !hair) n = weave(n, vWorldPos, vUv);
    float a = roughness * roughness;
    vec3 diffuseColor = base * (1.0 - metallic);
    float NdotV = max(dot(n, v), 1e-4);
    vec3 l = kSunDir;
    vec3 h = normalize(l + v);
    float NdotL = leaf ? max((dot(n, l) + 0.5) / 1.5, 0.0) : max(dot(n, l), 0.0);
    float NdotH = max(dot(n, h), 0.0);
    vec3 F = fresnelSchlick(max(dot(v, h), 0.0), f0);
    vec3 spec = F * distributionGGX(NdotH, a) * visibilitySmith(NdotL, NdotV, a);
    vec3 diffuse = (1.0 - F) * diffuseColor / PI;
    const vec3 kWrap = vec3(0.5, 0.25, 0.18);
    vec3 diffuseL = skin ? max((dot(n, l) + kWrap) / (1.0 + kWrap), 0.0) : vec3(NdotL);
    float shadow = (uDebugOff & 1u) != 0u ? 1.0 :
        (leaf || skin || dot(geomN, l) > 0.0 ? sunShadow(vWorldPos, geomN) : 0.0);
    bool road = vMaterial == kAsphaltMaterial || vMaterial == kDirtTrackMaterial;
    shadow *= road ? 1.0 : cloud;
    vec3 color = (diffuse * diffuseL + spec * NdotL) * kSunColor * kSunIlluminance * shadow;
    bool glass = vMaterial == kGlassMaterial || vMaterial == kCarGlassMaterial;
    float sheenRough = glass ? 0.3 : vMaterial == kCorrugatedMaterial ? 0.55 : skin ? 0.28 : 0.0;
    if (sheenRough > 0.0) {
        float aS = sheenRough * sheenRough;
        vec3 sheen = F * distributionGGX(NdotH, aS) * visibilitySmith(NdotL, NdotV, aS);
        color += (glass ? 0.5 : skin ? 0.3 : 0.35) * sheen * kSunColor * kSunIlluminance * NdotL * shadow;
    }
    vec3 r = reflect(-v, n);
    vec3 envSpec = textureLod(uEnvMap, r, roughness * kEnvMaxLod).rgb;
    vec3 envF = envBRDF(f0, roughness, NdotV);
    color += occlusion * (diffuseColor * skyIrradiance(n) + envSpec * envF);
    if (hair) {
        vec3 t2 = normalize(strand - n * 0.15);
        float d2 = dot(t2, h), s2 = pow(sqrt(max(1.0 - d2 * d2, 0.0)), 12.0);
        color += 0.04 * s2 * base * kSunColor * kSunIlluminance * shadow * smoothstep(-0.1, 0.3, dot(n, l));
    }
    if (fabric && !hair)
        color += occlusion * 0.25 * pow(1.0 - NdotV, 3.0) * diffuseColor *
                 (skyIrradiance(n) + kSunColor * kSunIlluminance * NdotL * shadow / PI);
    if (paint) {
        const float kCoat = 0.05, aCoat = kCoat * kCoat;
        float coatF = envBRDF(vec3(0.04), kCoat, NdotV).x;
        float sunF = fresnelSchlick(max(dot(v, h), 0.0), vec3(0.04)).x;
        float coatSpec = sunF * distributionGGX(NdotH, aCoat) * visibilitySmith(NdotL, NdotV, aCoat);
        color = color * (1.0 - coatF) + coatSpec * kSunColor * kSunIlluminance * NdotL * shadow +
                occlusion * coatF * textureLod(uEnvMap, r, kCoat * kEnvMaxLod).rgb;
    }
    vec3 glow = emissive * (1.0 - envF) * (1.0 + uDaylight.z);
    if (vMaterial == kLampMaterial) glow += vColor * (kLampGlow * uDaylight.z);
    vec3 fogRay = vWorldPos - uCameraPos;
    if (road) color *= roadCloudShadow(cloud, fogRay.xz);
    float fog = fogAmount(uCameraPos, vWorldPos);
    vec3 lit = fog > 0.0 ? mix(color, fogRadiance(normalize(fogRay), length(fogRay)), fog) : color;
    float transmission = (vMaterial == kGlassMaterial || (vWindowId >> 31) != 0u || (vMaterial == kGroundMaterial && uFarMask.z >= 2)) ? exp(-length(fogRay) / 180000.0) : 1.0 - fog;
    oColor = vec4(nightLight(lit) + transmission * (glow + headlightGlow(geomN, base)), 1.0);
}
void main() {
    shadeMain();
    alphaOutput();
}
