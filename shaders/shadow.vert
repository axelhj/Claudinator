#version 460 core
                                                                                           
                                                                   

layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aUv;
layout(location = 1) in uint aNormalMaterial;                               
layout(location = 5) in uint aWindowId;
layout(location = 6) in vec4 iPosYaw;                                        
layout(location = 7) in vec4 iTintScale;
#include "skin.glsl"

uniform mat4 uLightViewProj;
uniform vec3 uOffset;                                
uniform bool uInstanced;
uniform vec3 uFacing;                                                          
uniform vec3 uEye;                                                           
uniform int uDither;                              
uniform float uFade;
uniform float uTerrainMorph = -1.0;
uniform vec2 uFadeRange;
#include "bend.glsl"

out vec2 vUv;
flat out uint vMaterial;
flat out uint vWindowId;
flat out float vFade;

void main() {
    vUv = aUv;
    uint aMaterial = aNormalMaterial >> 24;
    vMaterial = aMaterial;
    vWindowId = aWindowId;
    vec3 pos = aPos;
    if (aMaterial == 0u) {
        float morph = uTerrainMorph >= 0.0 ? uTerrainMorph : 1.0;
        pos.y = mix(uintBitsToFloat(aWindowId), pos.y, morph);
        vWindowId = 0u;
    }
    vFade = uFade;
    if (skinned()) {
        vec3 n = vec3(0.0, 1.0, 0.0);
        skin(pos, n, aMaterial == 20u);
    }
    if (uInstanced) {
        if (uFadeRange.y > 0.0) {
            float d = length((uEye - iPosYaw.xyz - uOffset).xz);
            vFade = 1.0 - smoothstep(uFadeRange.x, uFadeRange.y, d);
            if ((uDither == 1 && vFade <= 0.0) || (uDither == 2 && vFade >= 1.0)) {
                gl_Position = vec4(0.0);
                return;
            }
        }
        float yaw = iPosYaw.w;
        if (aMaterial == 18u && (aWindowId & 1u) == 0u) {                                  
            vec2 d = normalize(uFacing.xz + vec2(1e-6, 0.0));
            yaw = atan(d.x, d.y);
        }
        float c = cos(yaw), s = sin(yaw);
        pos = bend(vec3(mat2(c, -s, s, c) * pos.xz, pos.y).xzy * iTintScale.w + iPosYaw.xyz, iPosYaw.xyz);
    }
    gl_Position = uLightViewProj * vec4(pos + uOffset, 1.0);
}
