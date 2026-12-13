#version 460 core
                                                              

layout(location = 0) in vec3 aPos;
layout(location = 1) in uint aNormalMaterial;                                                  
layout(location = 2) in vec2 aUv;                                   
layout(location = 3) in vec3 aColor;                                     
layout(location = 5) in uint aWindowId;                     
                                                                                                
layout(location = 6) in vec4 iPosYaw;
layout(location = 7) in vec4 iTintScale;
#include "skin.glsl"

invariant gl_Position;                                                                    

                                                                                          
                                                                                              
                                                                        
uniform mat4 uViewProj;
uniform vec3 uOffset;
uniform vec3 uTint;                            
uniform bool uInstanced;
uniform vec3 uEye;                                                          
                                                                                               
                                                                                             
                                    
uniform int uFadeMode;
uniform float uFade;
uniform float uTerrainMorph = -1.0;
uniform vec2 uFadeRange;
uniform vec2 uNearTreeFade;
flat out int vMiddlePhase;
uniform vec2 uPlantVisibility;
#include "bend.glsl"

out vec3 vWorldPos;                 
out vec3 vNormal;
out vec2 vUv;
out vec3 vColor;
flat out uint vMaterial;
flat out uint vWindowId;
flat out float vFade;
flat out uint vTransitionId;

                                              
vec3 octNormal(uint bits) {
    vec2 f = vec2(float(bits & 0xfffu), float((bits >> 12) & 0xfffu)) / 4095.0 * 2.0 - 1.0;
    vec3 n = vec3(f, 1.0 - abs(f.x) - abs(f.y));
    float t = max(-n.z, 0.0);
    n.xy += mix(vec2(t), vec2(-t), greaterThanEqual(n.xy, vec2(0.0)));
    return normalize(n);
}

void main() {
    vTransitionId = 0u;
    vWindowId = aWindowId;
    uint aMaterial = aNormalMaterial >> 24;
    vec3 pos = aPos, normal = octNormal(aNormalMaterial), color = aColor;
    if (aMaterial == 0u) {
        float morph = uTerrainMorph >= 0.0 ? uTerrainMorph :
                      (uFadeMode == 1 || uFadeMode == 3) ? uFade : 1.0;
        pos.y = mix(uintBitsToFloat(aWindowId), pos.y, morph);
        vWindowId = 0u;
    }
    vFade = uFade;
    vMiddlePhase = 0;
    if (skinned()) {
        skin(pos, normal, aMaterial == 20u);                                           
        if (aMaterial == 19u) color *= skinTint();                       
    }
    if (uInstanced) {
        uvec3 key = floatBitsToUint(iPosYaw.xyz + uOffset);
        uint id = key.x * 0x9e3779b9u ^ key.z * 0x85ebca6bu ^ key.y;
        vTransitionId = (id & 0x7fffffffu) | 1u;
        if (uFadeRange.y > 0.0) {
            float d = length((uEye - iPosYaw.xyz - uOffset).xz);
            vFade = 1.0 - smoothstep(uFadeRange.x, uFadeRange.y, d);
            if (uFadeMode == 5) {
                float incoming = smoothstep(uNearTreeFade.x, uNearTreeFade.y, d);
                vMiddlePhase = incoming < 1.0 ? 1 : 0;
                vFade *= incoming;
            }
            if ((uFadeMode == 5 && vFade <= 0.0) || ((uFadeMode == 1 || uFadeMode == 3) && vFade <= 0.0) || ((uFadeMode == 2 || uFadeMode == 4) && vFade >= 1.0)) {
                gl_Position = vec4(2.0, 0.0, 0.0, 1.0);
                return;
            }
        }
        vec2 axis;
        bool grassCard = aMaterial == 16u && (aWindowId & 64u) != 0u;
        if (grassCard || (aMaterial == 18u && (aWindowId & 1u) == 0u)) {
            axis = normalize((uEye - iPosYaw.xyz - uOffset).zx + vec2(0.0, 1e-6));
        } else axis = vec2(cos(iPosYaw.w), sin(iPosYaw.w));
        if (grassCard) vWindowId ^= (floatBitsToUint(iPosYaw.w) * 0x9E3779B1u) & 0x0FFFFF00u;
        mat2 turn = mat2(axis.x, -axis.y, axis.y, axis.x);
        float scale = iTintScale.w;
        if (uPlantVisibility.y > 0) scale *= 1 - smoothstep(uPlantVisibility.x, uPlantVisibility.y, length(uEye - iPosYaw.xyz - uOffset));
        bool crop = aMaterial == 16u && (aWindowId & 32u) != 0u;
        if (crop) scale *= 1.0 - smoothstep(160.0, 250.0, length(uEye - iPosYaw.xyz - uOffset));
        if (aMaterial == 16u && !crop && ((aWindowId & 15u) == 4u || (aWindowId & 128u) != 0u))                                          
            scale *= 1.0 - smoothstep(10.0, 18.0, length((uEye - iPosYaw.xyz - uOffset).xz));
        pos = bend(vec3(turn * pos.xz, pos.y).xzy * scale + iPosYaw.xyz, iPosYaw.xyz);
        normal = vec3(turn * normal.xz, normal.y).xzy;
                                                                                              
                                                                       
        if (aMaterial != 5u && aMaterial != 9u && aMaterial != 10u && aMaterial != 20u && aMaterial < 27u)
            color *= iTintScale.rgb;
        if (aMaterial == 27u) {                                                           
            uvec3 b = floatBitsToUint(iPosYaw.xyz);
            vWindowId ^= ((b.x * 0x9E3779B1u) ^ (b.z * 0x85EBCA77u) ^ b.y) & ~15u;
        }
    }
    vWorldPos = pos + uOffset;
    vNormal = normal;
    vUv = aUv;
    vColor = color * uTint;
    vMaterial = aMaterial;
    gl_Position = uViewProj * vec4(vWorldPos, 1.0);
}
