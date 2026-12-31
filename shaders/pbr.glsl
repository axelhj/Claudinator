#include "draw.glsl"
#include "common.glsl"
#include "window.glsl"
#include "fence.glsl"
#include "foliage.glsl"
#include "impostor.glsl"
#include "lod_fade.glsl"
#include "sign.glsl"
const uint kCarPaintMaterial = 19u, kCorrugatedMaterial = 7u;
const uint kLampMaterial = 28u, kCarGlassMaterial = 29u, kCropMaterial = 15u;
const uint kSkinMaterial = 21u, kClothMaterial = 22u, kPlaidMaterial = 24u;
const uint kHairStrand = 1u << 30;
const float kLampGlow = 2.5;
#include "clouds.glsl"
layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) in vec3 vColor;
layout(location = 9) in float vPineCover;
#ifdef PBR_TREE_ATLAS
const uint vMaterial = kImpostorMaterial;
#elif defined(PBR_BARK)
const uint vMaterial = 17u;
#elif defined(PBR_LEAVES)
const uint vMaterial = kLeavesMaterial;
#else
layout(location = 4) flat in uint vMaterial;
#endif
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
#include "terrain_shadows.glsl"
#include "lighting.glsl"
#include "roof_distance.glsl"
mat3 cotangentFrame(vec3 n, vec3 p, vec2 uv) {
    vec3 dp1 = dFdx(p), dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, n), dp1perp = cross(n, dp1);
    vec3 t = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 b = dp2perp * duv1.y + dp1perp * duv2.y;
    float invMax = inversesqrt(max(max(dot(t, t), dot(b, b)), 1e-30));
    return mat3(t * invMax, b * invMax, n);
}
#include "distant_forest.glsl"
#include "terrain.glsl"
#include "weathering.glsl"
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
#include "cinders.glsl"
#include "quarry.glsl"
#include "surface_weather.glsl"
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
#include "fire_window.glsl"
#include "street_lights.glsl"
#include "inland_ripples.glsl"
#include "pbr_coverage.glsl"
#include "tree_shadow.glsl"
#include "forest_crowns.glsl"
void shadeMain() {
    if ((uGroundOnly && vMaterial != kGroundMaterial) || (uSkipGround && vMaterial == kGroundMaterial)) discard;
    if (vMaterial == kCarGlassMaterial) {
        float facing = abs(dot(normalize(vNormal),normalize(uCameraPos-vWorldPos)));
        if (vWindowId==0x58000000u) fragmentAlpha *= .17 + .53*pow(1.-min(facing,1.),3.);
        else if (streetPane()) fragmentAlpha *= 1.-streetVisibility()*(.72-.65*pow(1.-min(facing,1.),2.));
        else if ((vWindowId>>24u)==0x57u) {
            float openLobby = float(vWindowId&0xffffffu)==uLobbyWindow.x ? uLobbyWindow.y : 0.;
            if (uOpeningCount == 0) openLobby *= officeVisibility(normalize(vNormal));
            fragmentAlpha *= mix(1.,.54+.42*pow(1.-min(facing,1.),2.),openLobby);
        } else fragmentAlpha *= vWindowId == 1u ? .045 + .24 * pow(1.-min(facing,1.),4.) : .5;
    }
    for (int i = 0; i < uOpeningCount; ++i) {
        vec4 hole = uOpenings[2*i], plane = uOpenings[2*i+1];
        vec3 p = vWorldPos - hole.xyz;
        if (p.y >= -0.02 && p.y < plane.z && abs(dot(p.xz, vec2(plane.y, -plane.x))) < hole.w &&
            abs(dot(p.xz, plane.xy)) < plane.w) discard;
    }
#ifdef PBR_TREE_ATLAS
    // Atlas trees use the per-root stream selection in pbr.vert. They are
    // never terrain tiles, building openings or cell-opacity transitions.
    fragmentPhase = uFadeMode == 5 ? vMiddlePhase : transitionPhase();
    fragmentAlpha = lodOpacity(vFade);
#else
    applyCoverage();
#ifdef PBR_GROUND_BACKUP
    if (uGroundBackup) { oColor = vec4(nightLight(vColor), 1.0); return; }
#endif
#endif
    if (vWindowId == 0x7FFFE130u) {
        if (vMaterial == kGlassMaterial) {
            float facing = abs(dot(normalize(vNormal), normalize(uCameraPos - vWorldPos)));
            fragmentAlpha *= .14 + .34 * pow(1.0 - min(facing, 1.0), 3.0);
            oColor = vec4(vColor, 1.0);
            return;
        }
        alphaPartition();
        oColor = vec4(indoorLook(vMaterial, vColor, normalize(vNormal), vWorldPos, vUv), 1.0);
        return;
    }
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
    }
    alphaPartition();
    if (vMaterial==kLeavesMaterial && vWindowId==kForestCrowns) {
        oColor=vec4(crownColour(vUv,vColor,vWorldPos),1.);
        return;
    }
    if (impostor && !impostorKeep(vWindowId, vUv, impostorAlbedo)) discard;
    bool leaf = vMaterial == kLeavesMaterial;
    bool moss = leaf && (vWindowId & 15u) == 5u;
    float leafShade = leaf ? foliageLeaf(vWindowId,vUv) : 1.0;
    if (leafShade <= 0.0 || (leaf && foliageAlpha < 0.5)) discard;
    if (leaf && (uDebugOff&128u)==0u && insideCrownCard(vWindowId,uCameraPos-vWorldPos,leafShade)) discard;
    if (leaf && (vWindowId & 32u) != 0u) leafShade = max(leafShade, 1.15);
    float cloud = surfaceCloudShadow(vWorldPos);
    vec3 geomN = normalize(vNormal);
    if (!gl_FrontFacing && vMaterial != kLeavesMaterial) geomN = -geomN;
    vec3 v = normalize(uCameraPos - vWorldPos);
    if (impostor) {
        float distanceToCamera = length(uCameraPos - vWorldPos);
        vec3 colour = atlasLight(impostorAlbedo.rgb,geomN,v,distanceToCamera,cloud,vColor,vWindowId);
        float fog = fogAmount(uCameraPos, vWorldPos);
        oColor = vec4(nightLight(fog > 0.0 ? mix(colour, fogRadiance(-v, distanceToCamera), fog) : colour), 1.0);
        return;
    }
#include "inland_water.glsl"
    bool lobbyProxy = vMaterial == kGlassMaterial && vWindowId == 0x57000000u;
    vec3 base, n;
    float roughness, occlusion, metallic = 0.0, dirtShadow = 1.0;
    if (vMaterial == kGroundMaterial) {
        bool quarry = (vWindowId & ~4u) == 0x514d0000u;
        TerrainSurface t = TerrainSurface(vec3(0.), 1., 1., geomN);
        // Keep texture derivatives coherent at a quarry's feathered rim.
        if (vWindowId != 0x514d0004u)
            t = terrainSurface(vWorldPos, geomN, quarry ? vec2(0.) : vUv, vColor, uFarMask.z);
        if (quarry) quarryFinish(t, geomN, vUv);
        base = t.albedo;
        roughness = clamp(t.roughness, 0.04, 1.0);
        occlusion = t.occlusion;
        n = t.n;
    } else {
        vec2 materialUv = (vWindowId >> 31) != 0u && !leaf && abs(geomN.y) < .3
            ? vUv * vec2(3., 3.5) : vUv;
        vec3 tc = vec3(materialUv / kMaterialTile, float(lobbyProxy ? kCarGlassMaterial : streetPane() ? kGlassMaterial : vMaterial));
        vec4 albedoRough = texture(uAlbedo, tc);
        vec4 detail = texture(uDetail, tc);
        vec3 tn = vec3(detail.xy * 2.0 - 1.0, 0.0);
        tn.z = sqrt(max(1.0 - dot(tn.xy, tn.xy), 0.0));
        n = normalize(cotangentFrame(geomN, vWorldPos, vUv) * tn);
        roughness = clamp(albedoRough.a, 0.04, 1.0);
        metallic = detail.a;
        occlusion = detail.b;
        base = (vPineCover<0. ? vec3(1.) : vColor) * albedoRough.rgb * leafShade;
        if (((vWindowId>>24u)==0x59u || (vWindowId>>24u)==0x5Au) && vMaterial>=2u && vMaterial<=8u)
            weatherFacade(vWindowId,vWorldPos-uOffset,geomN,length(uCameraPos-vWorldPos),base,roughness,n);
        if (vWindowId==0x53480000u && vMaterial==2u)
            masonry(vUv,geomN,base,roughness,occlusion,n);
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
            float cover = smoothstep(0.0, 1.0, 0.45 * graze) * 0.85 + 0.15 * (1. - smoothstep(.02,.1,v.y));
            float dist = length(uCameraPos - vWorldPos);
            cover *= smoothstep(15.0, 40.0, dist);
            cover = max(cover, 0.85 * smoothstep(40.0, 100.0, dist));
            float growth = groundNoise(vWorldPos.xz,ivec2(1,0),11,vec2(0),0.);
            float tone = mix(0.73, 1.02, growth) * mix(0.85, 1.0, max(dot(geomN, kSunDir), 0.0));
            base = mix(base, vColor * tone, cover);
            occlusion = mix(occlusion, 0.85, cover);
            n = normalize(mix(n, geomN, cover));
        }
    }
    if (vMaterial == kPavingMaterial) paving(vUv, geomN, vWorldPos, base, roughness, occlusion, n);
    else if (vMaterial == kAsphaltMaterial) {
        vec3 roadBase=base;
        vec3 surface=vec3(roughness,occlusion,metallic);
        asphalt(vUv, base, roughness, occlusion, metallic);
        if (vPineCover>0.) {
            float wear = smoothstep(.02,.94,vPineCover);
            float tone = .90+.13*groundNoise(vWorldPos.xz,ivec2(27,0),200,vec2(0),0.);
            base = mix(base,roadBase*tone,wear);
            roughness=mix(roughness,surface.x-.045,wear);
            occlusion=mix(occlusion,surface.y,wear);
            metallic=mix(metallic,surface.z,wear);
        }
        if (uFarTileLevel >= 0 && vWindowId != 0u && vWindowId != kAirfieldPavement) farRoadPaint(vUv, vWindowId, base);
    } else if (vMaterial == kKerbMaterial) base *= 1.0 - 0.6 * kerbJoints(vUv.x, max(fwidth(vUv.x), 1e-4));
    else if (vMaterial == kDirtTrackMaterial) dirtShadow = dirtFinish(geomN, base, roughness, occlusion, metallic, n);
    else if (vMaterial == kSignMaterial) base = signAlbedo(vWindowId, vUv, vColor);
    if (vWindowId == kAirfieldPavement || vWindowId == kAirfieldGrass) hubMarkings(vUv, vMaterial, base);
    if ((vWindowId>>24u)==0x6Cu && (vMaterial==kConcreteLayer || vMaterial==32u))
        distantRooftop(vWindowId,vUv,base);
    bool paint = vMaterial == kCarPaintMaterial && (vWindowId&0xfffc0000u)!=0x53440000u;
    if (paint) {
        bool metallicFinish = vWindowId == 0x4D455441u;
        roughness = (metallicFinish ? .235 : .36) + (roughness - .16);
        metallic = metallicFinish ? .81 : .12;
    }
    if (leaf && vWindowId==0x46494300u) roughness=.24;
    vec3 emissive=shadeCinders(geomN,base,roughness,metallic);
    surfaceWeather(geomN, base, roughness, metallic, n);
    vec3 f0 = mix(vec3(0.04), base, metallic);
    if (uDaylight.z > .001 && uFarMask.z >= 2 && vMaterial == kGroundMaterial) emissive = distantCityGlow(vWorldPos);
    if (vWindowId == 0x7FFFE131u && (vMaterial == 5u || vMaterial == 2u))
        emissive = base * vec3(.92, .99, 1.08) * (.16 + .53 * max(geomN.y, 0.0)) * uDaylight.z;
    else if (!lobbyProxy && vMaterial != kAsphaltMaterial) shadeWindows(v, geomN, leaf, base, roughness, f0, metallic, occlusion, n, emissive);
    bool skin = vMaterial == kSkinMaterial;
    bool fabric = vMaterial >= kClothMaterial && vMaterial <= kPlaidMaterial;
    bool hair = fabric && (vWindowId & kHairStrand) != 0u;
    vec3 strand = vec3(0.0);
    if (hair) {
        float k = vUv.x * 8.0, fibre = fract(sin(floor(k) * 12.9898 + float(vWindowId & 1023u)) * 43758.5453) - .5;
        fibre *= 1.0 - smoothstep(.34, 1.2, fwidth(k));
        float edge = sin(PI * clamp(vUv.x, 0.0, 1.0));
        base = vColor * (.73 + .18 * edge) * (1.0 + .38 * fibre) * mix(.83, 1., smoothstep(0., .028, vUv.y));
        roughness = .78, metallic = 0.0, f0 = vec3(.024), occlusion *= .86 + .14 * edge;
        vec3 dp1 = dFdx(vWorldPos), dp2 = dFdy(vWorldPos);
        vec2 du1 = dFdx(vUv), du2 = dFdy(vUv);
        strand = dp2 * du1.x - dp1 * du2.x;
        strand = dot(strand, strand) > 1e-20 ? normalize(strand) : normalize(cross(n, vec3(0.0, 1.0, 0.0)) + 1e-4);
    }
    if (fabric && !hair) {
        n = weave(n, vWorldPos, vUv);
        roughness = max(roughness, .89);
        f0 *= .34;
    }
    float footprint = specularFootprint(dFdx(n),dFdy(n));
    float a = specularAlpha(roughness,footprint);
    vec3 diffuseColor = base * (1.0 - metallic);
    bool canopy = leaf && canopyLeaf(vWindowId);
    float NdotV = canopy ? max(.24, abs(dot(n, v))) : max(dot(n, v), 1e-4);
    vec3 l = kSunDir;
    vec3 h = normalize(l + v + vec3(1e-7));
    float NdotL = leaf ? max((dot(n, l) + 0.5) / 1.5, 0.0) : max(dot(n, l), 0.0);
    float NdotH = max(dot(n, h), 0.0);
    vec3 F = fresnelSchlick(max(dot(v, h), 0.0), f0);
    vec3 spec = F * distributionGGX(NdotH, a) * visibilitySmith(NdotL, NdotV, a);
    if (canopy) spec = canopyHighlight(spec,base,dot(-v,l));
    vec3 diffuse = (1.0 - (canopy ? min(F,vec3(.06)) : F)) * diffuseColor / PI;
    const vec3 kWrap = vec3(.44, .335, .29);
    vec3 diffuseL = skin ? max((dot(n, l) + kWrap) / (1.0 + kWrap), 0.0) : vec3(NdotL);
    if (fabric && !hair) diffuseL = vec3(max((dot(n,l) + .21) / 1.21, 0.0));
    float shadow = (uDebugOff & 1u) != 0u ? 1.0 :
        (leaf || skin || fabric || dot(geomN, l) > 0.0 ? sunShadow(vWorldPos, geomN) : 0.0);
    bool road = vMaterial == kAsphaltMaterial || vMaterial == kDirtTrackMaterial;
    if (leaf && (vWindowId & 15u) != 11u) shadow = mix(.45,1.,shadow);
    shadow *= road ? dirtShadow : cloud;
    vec3 color = (diffuse * diffuseL + spec * NdotL) * kSunColor * kSunIlluminance * shadow;
    color *= mix(vec3(1.0), vec3(1.36, 1.28, 1.14), uDaylight.w);
    bool glass = vMaterial == kGlassMaterial || vMaterial == kCarGlassMaterial;
    float sheenRough = glass ? 0.3 : vMaterial == kCorrugatedMaterial ? 0.55 : skin ? 0.28 : 0.0;
    if (sheenRough > 0.0) {
        float aS = specularAlpha(sheenRough,footprint);
        vec3 sheen = F * distributionGGX(NdotH, aS) * visibilitySmith(NdotL, NdotV, aS);
        color += (glass ? 0.5 : skin ? 0.12 : 0.35) * sheen * kSunColor * kSunIlluminance * NdotL * shadow;
    }
    vec3 r = reflect(-v, n);
    vec3 envSpec = textureLod(uEnvMap, r, roughness * kEnvMaxLod).rgb;
    vec3 envF = envBRDF(f0, roughness, NdotV) * (canopy ? .18 : 1.);
    if (paint || (vMaterial==kCarGlassMaterial && vWindowId<=1u))
        envSpec = panelReflection(envSpec,r.y,roughness*.35);
    if (road && uWeather.y > .001) {
        float film = uWeather.y * (1. - smoothstep(.12, .39, roughness));
        // Preserve the cloud detail reflected in a puddle, then shape
        // the overcast sky from a bright horizon to a dark zenith.
        float openSky = smoothstep(-.06,.12,r.y);
        vec3 storm = mix(vec3(.71,.78,.85),vec3(.21,.29,.39),sqrt(max(0.,r.y)));
        envSpec = mix(envSpec, storm, .78*film*openSky);
    }
    color += occlusion * (diffuseColor * skyIrradiance(n) + envSpec * envF);
    if (lobbyProxy || (vMaterial==kCarGlassMaterial && (vWindowId>>24u)==0x57u) ||
        (glass && vWindowId==0x58000000u)) {
        color=lobbyGlass(color,r,geomN,n,envSpec,lobbyProxy);
    }
    if (hair) {
        vec3 t2 = normalize(strand - n * 0.15);
        float d2 = dot(t2, h), s2 = pow(sqrt(max(1.0 - d2 * d2, 0.0)), 12.0);
        color += 0.04 * s2 * base * kSunColor * kSunIlluminance * shadow * smoothstep(-0.1, 0.3, dot(n, l));
    }
    if (fabric && !hair)
        color += occlusion * 0.25 * pow(1.0 - NdotV, 3.0) * diffuseColor *
                 (skyIrradiance(n) + kSunColor * kSunIlluminance * NdotL * shadow / PI);
    if (paint) {
        const float kCoat = .07;
        float aCoat = specularAlpha(kCoat,footprint);
        float coatF = envBRDF(vec3(0.04), kCoat, NdotV).x;
        float sunF = fresnelSchlick(max(dot(v, h), 0.0), vec3(0.04)).x;
        float coatSpec = sunF * distributionGGX(NdotH, aCoat) * visibilitySmith(NdotL, NdotV, aCoat);
        color = color * (1.0 - coatF) + coatSpec * kSunColor * kSunIlluminance * NdotL * shadow +
                occlusion * coatF * panelReflection(textureLod(uEnvMap,r,kCoat*kEnvMaxLod).rgb,r.y,.01);
    }
    vec3 glow = emissive * (1.0 - envF) * (1.0 + uDaylight.z);
    if (uShowroom.w!=0.) glow += displayLighting(vWorldPos,n,paint ? reflect(-v,geomN) : r,base,roughness,metallic,paint);
    facadeLighting(color,glow);
    glow += lanterns(n,base,v,roughness);
    if (uFacadeCount.w>0.) glow+=signals(n,base);
    vec3 fogRay = vWorldPos - uCameraPos;
    glow += cityBounce(diffuseColor,geomN,occlusion,fogRay);
    glow += facadeBounce(vMaterial,diffuseColor,n,occlusion,fogRay);
    if (uSkinBase>=0 && uLobbyCeiling.w>1. && (skin || fabric))
        glow+=occupantLight(vWorldPos,diffuseColor,n,NdotV)*occlusion;
    if (road) color *= roadCloudShadow(cloud, fogRay.xz);
    float fog = fogAmount(uCameraPos, vWorldPos);
    vec3 lit = fog > 0.0 ? mix(color, fogRadiance(normalize(fogRay), length(fogRay)), fog) : color;
    float transmission = (vMaterial == kGlassMaterial || streetPane() || (vWindowId >> 31) != 0u || (vMaterial == kGroundMaterial && uFarMask.z >= 2)) ? exp(-length(fogRay) / 180000.0) : 1.0 - fog;
    oColor = vec4(nightLight(lit) + transmission * (glow + headlightGlow(geomN, base)), 1.0);
}
void main() { shadeMain(); alphaOutput(); }
