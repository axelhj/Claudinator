#version 460 core
                                                                                        
                                                                                            
                                                             
#include "common.glsl"
#include "window.glsl"
#include "fence.glsl"
#include "foliage.glsl"
#include "impostor.glsl"
#include "lod_fade.glsl"
#include "sign.glsl"
const uint kCarPaintMaterial = 19u;                                              
const uint kCorrugatedMaterial = 7u;                              
const uint kLampMaterial = 28u;                                        
                                                                                               
                                                                                           
                                                                                      
const uint kCarGlassMaterial = 29u;
const uint kCropMaterial = 15u;                                          
const uint kSkinMaterial = 21u;                                                             
const uint kClothMaterial = 22u, kPlaidMaterial = 24u;                                        
const uint kHairStrand = 1u << 30;                                                                     
const float kLampGlow = 2.5;                                                               
#include "clouds.glsl"
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;
in vec3 vColor;
flat in uint vMaterial;
flat in uint vWindowId;
flat in float vFade;
uniform vec3 uCameraPos;
uniform vec3 uCameraForward;
#ifndef EARLY_DEPTH
uniform vec4 uInteriorDoor;                                                          
uniform vec4 uInteriorPlane;                                              
#endif
                                                                                          
                                                           
uniform uint uDebugOff;
uniform float uCloudTime;                                             
                                                                                                 
                                                                                        
                                               
uniform ivec3 uFarMask = ivec3(0);
layout(binding = 12) uniform usampler2D uFarCells;
uniform float uShadowSlack = 0.0;                                                            
                                                                  
layout(binding = 2) uniform samplerCube uEnvMap;                            
layout(binding = 3) uniform sampler2DArray uAlbedo;                                   
layout(binding = 4) uniform sampler2DArray uDetail;                                          
uniform vec3 uSkySH[9];                                          
const float kEnvMaxLod = 6.0;                                                
                                                                          
const int kCascades = 2;
layout(binding = 1) uniform sampler2DArrayShadow uShadowMap;
uniform mat4 uShadowMatrix[kCascades];                                            
uniform float uShadowFar[kCascades];                                          
uniform float uShadowTexel[kCascades];                             
out vec4 oColor;

                                                                      
float sampleCascade(int i, vec3 pos, vec3 n) {
                                                                             
                                                                         
    vec3 p = (uShadowMatrix[i] * vec4(pos + n * (1.5 * uShadowTexel[i] + uShadowSlack), 1.0)).xyz;
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0).xy);
    float lit = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            lit += texture(uShadowMap, vec4(p.xy + vec2(x, y) * texel, float(i), p.z));
    return lit / 9.0;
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

void main() {
#ifndef EARLY_DEPTH
    gl_SampleMask[0] = vMaterial == kCarGlassMaterial ? 0x5 : -1;
    if (uInteriorDoor.w > 0.0) {
        vec3 p = vWorldPos - uInteriorDoor.xyz;
        vec2 f = uInteriorPlane.xy;
        if (p.y >= -0.02 && p.y < uInteriorPlane.z &&
            abs(dot(p.xz, vec2(f.y, -f.x))) < uInteriorDoor.w &&
            abs(dot(p.xz, f)) < uInteriorPlane.w) discard;
    }
    if (vWindowId == 0x7FFFE130u) {                        
        oColor = vec4(indoorLook(vMaterial, vColor, normalize(vNormal), vWorldPos, vUv), 1.0);
        return;
    }
#endif
    if (!lodFadeKeep(vFade) || !farTileKeep(vWorldPos.xz + uRenderOrigin)) discard;
    if (uFarMask.z != 0) {
        ivec2 c = ivec2(floor(vWorldPos.xz / 256.0)) - uFarMask.xy;
        if (all(greaterThanEqual(c, ivec2(0))) && all(lessThan(c, textureSize(uFarCells, 0)))) {
            uint cover = texelFetch(uFarCells, c, 0).r;
            if (cover == 255u || (cover > 0u && lodFadeNoise(floor(gl_FragCoord.xy)) < float(cover) / 255.0))
                discard;
        }
    }
    if (vMaterial == kFenceMaterial && (!fenceKeep(vWindowId, vUv) || fenceHole(vWindowId, vWorldPos))) discard;
    bool impostor = vMaterial == kImpostorMaterial;
    vec4 impostorAlbedo = vec4(0.0);
    if (impostor) {
        vec3 ray = uCameraPos - vWorldPos;
        if (treeCanopyBlend(length(ray)) > lodFadeNoise(gl_FragCoord.xy + vec2(23.0, 41.0)) ||
            !impostorFacing(vWindowId, normalize(ray), foliageDither()) ||
            !impostorKeep(vWindowId, vUv, impostorAlbedo)) discard;
    }
    bool leaf = vMaterial == kLeavesMaterial;
    float leafShade = vMaterial == kLeavesMaterial ? foliageLeaf(vWindowId, vUv) : 1.0;
    if (leafShade <= 0.0) discard;
    if (leaf && (vWindowId & 32u) != 0u) leafShade = max(leafShade, 1.15);
#ifdef DEPTH_ONLY
    oColor = vec4(0.0);
    return;
#endif
    vec3 geomN = normalize(vNormal);
                                                                                        
    if (!gl_FrontFacing && vMaterial != kLeavesMaterial) geomN = -geomN;
    vec3 v = normalize(uCameraPos - vWorldPos);
    if (impostor) {
        vec3 dpdu, dpdv;
        uvTangents(vWorldPos, vUv, dpdu, dpdv);
        vec3 t = normalize(dpdu), b = normalize(dpdv), o = normalize(cross(t, b));
        if (dot(o, v) < 0.0) o = -o;
        vec4 packedNormal = texture(uImpostorNormal, vec3(vUv, float(vWindowId)));
        vec3 nb = packedNormal.xyz / max(packedNormal.a, 1e-3) * 2.0 - 1.0;
        vec3 n = normalize(t * nb.x + b * nb.y + o * abs(nb.z));
        float direct = max((dot(n, kSunDir) + 0.5) / 1.5, 0.0);
        float shadow = (uDebugOff & 1u) == 0u ? sunShadow(vWorldPos, geomN) : 1.0;
        shadow *= cloudShadow(vWorldPos + vec3(uRenderOrigin.x, 0.0, uRenderOrigin.y), uCloudTime);
        vec3 colour = vColor * impostorAlbedo.rgb * vec3(1.18, 1.16, 1.12) * (skyIrradiance(n) + kSunColor * (kSunIlluminance * direct * shadow / PI));
        float distanceToCamera = length(uCameraPos - vWorldPos);
        float fog = fogAmount(uCameraPos, vWorldPos);
        oColor = vec4(nightLight(mix(colour, fogRadiance(-v, distanceToCamera), fog)), 1.0);
        return;
    }
    if (vMaterial == 33u) {                        
        vec2 p = vWorldPos.xz + uRenderOrigin;
        float fp = max(length(dFdx(p)), length(dFdy(p)));
        float ripples = 1.0 - smoothstep(0.25, 2.2, fp);
        float river = step(0.5, vUv.y);
        vec2 drift = vNormal.xz * (9.0 * uCloudTime * river);
        p -= drift;
        float a = sin(dot(p, vec2(0.63, 1.84)) - uCloudTime * 1.7);
        float b = sin(dot(p, vec2(-1.16, 0.38)) + uCloudTime * 1.3);
        vec3 n = normalize(vec3(0.034 * a * ripples, 1.0, 0.047 * b * ripples));
        float fresnel = 0.023 + 0.977 * pow(1.0 - max(dot(n, v), 0.0), 5.0);
        vec3 shallow = vec3(0.085, 0.23, 0.19), deep = vec3(0.019, 0.078, 0.105);
        shallow = mix(shallow, vec3(0.12, 0.24, 0.19), river);
        vec3 body = mix(shallow, deep, smoothstep(0.0, mix(12.0, 3.2, river), vUv.x));
        vec3 reflected = textureLod(uEnvMap, reflect(-v, n), mix(1.5, 0.6, ripples)).rgb;
        vec3 water = mix(body, reflected, fresnel);
        float fog = fogAmount(uCameraPos, vWorldPos);
        oColor = vec4(nightLight(mix(water, fogRadiance(-v, length(uCameraPos - vWorldPos)), fog)), 1.0);
        return;
    }

    vec3 tc = vec3(vUv / kMaterialTile, float(vMaterial));
    vec4 albedoRough = texture(uAlbedo, tc);
    vec4 detail = texture(uDetail, tc);
    vec3 tn = vec3(detail.xy * 2.0 - 1.0, 0.0);
    tn.z = sqrt(max(1.0 - dot(tn.xy, tn.xy), 0.0));
    vec3 n = normalize(cotangentFrame(geomN, vWorldPos, vUv) * tn);

    float roughness = clamp(albedoRough.a, 0.04, 1.0);
    float metallic = detail.a;
    float occlusion = detail.b;

    vec3 base = vColor * albedoRough.rgb * leafShade;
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
    if (vMaterial == kGroundMaterial) {
        TerrainSurface t = terrainSurface(vWorldPos, geomN, vUv, vColor, uFarMask.z);
        base = t.albedo;
        roughness = clamp(t.roughness, 0.04, 1.0);
        occlusion = t.occlusion;
        n = t.n;
    }
    if (vMaterial == kPavingMaterial) paving(vUv, geomN, vWorldPos, base, roughness, occlusion, n);
    else if (vMaterial == kAsphaltMaterial) asphalt(vUv, base, roughness, occlusion, metallic);
    else if (vMaterial == kKerbMaterial) base *= 1.0 - 0.6 * kerbJoints(vUv.x, max(fwidth(vUv.x), 1e-4));
    else if (vMaterial == kSignMaterial) base = signAlbedo(vWindowId, vUv, vColor);
                                                                                           
                                 
    bool paint = vMaterial == kCarPaintMaterial;
    if (paint) roughness = 0.42, metallic = 0.12;
    vec3 f0 = mix(vec3(0.04), base, metallic);
    vec3 emissive = vec3(0.0);
    if (uDaylight.z > .001 && uFarMask.z >= 2 && vMaterial == kGroundMaterial) emissive = distantCityGlow(vWorldPos);
    shadeWindows(v, geomN, leaf, base, roughness, f0, metallic, occlusion, n, emissive);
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
    float shadow = leaf || skin || dot(geomN, l) > 0.0 ? sunShadow(vWorldPos, geomN) : 0.0;
    if ((uDebugOff & 1u) != 0u) shadow = 1.0;
    shadow *= cloudShadow(vWorldPos + vec3(uRenderOrigin.x, 0.0, uRenderOrigin.y), uCloudTime);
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
    float fog = fogAmount(uCameraPos, vWorldPos);
    vec3 lit = mix(color, fogRadiance(normalize(fogRay), length(fogRay)), fog);
    float transmission = (vMaterial == kGlassMaterial || (vWindowId >> 31) != 0u || (vMaterial == kGroundMaterial && uFarMask.z >= 2)) ? exp(-length(fogRay) / 180000.0) : 1.0 - fog;
    oColor = vec4(nightLight(lit) + transmission * glow, 1.0);
}
