#version 460 core
#include "draw.glsl"
#include "tree_view.glsl"
#include "grass_grade.glsl"
#include "distant_forest.glsl"
                                                                                           
                                                                   

layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aUv;
layout(location = 1) in uint aNormalMaterial;                               
layout(location = 5) in uint aWindowId;
#ifdef PBR_INSTANCED
layout(location = 6) in vec4 iPosYaw;                                        
layout(location = 7) in vec4 iTintScale;
#endif
#ifdef PBR_GPU_SKIN
#include "skin.glsl"
#include "packed_normal.glsl"
#endif

#include "bend.glsl"

layout(location = 0) out vec3 vWorldPos;
layout(location = 2) out vec2 vUv;
layout(location = 4) flat out uint vMaterial;
layout(location = 5) flat out uint vWindowId;
layout(location = 6) flat out float vFade;

void main() {
    vUv = aUv;
    uint aMaterial = aNormalMaterial >> 24;
    // The proxy begins beyond all local shadow cascades. Never cast
    // duplicate shadows while fine cells stream over the terrain tiles.
    if (aMaterial==16u && aWindowId==kForestCrowns) {
        gl_Position=vec4(2.,0.,0.,1.);
        return;
    }
    vMaterial = aMaterial;
    vWindowId = aWindowId;
    vec3 pos = aPos;
    if (aMaterial == 0u) {
        if (uTerrainMorph>0. && (aWindowId>>28u)==6u)
            pos.y += (float((aWindowId>>16u)&4095u)-2048.) * (uTerrainMorph/32.);
        vWindowId = 0u;
    }
    vFade = uFade;
    #ifdef PBR_GPU_SKIN
    if (skinned()) {
        vec3 n = octNormal(aNormalMaterial);
        skin(pos, n, aMaterial == 20u);
    }
    #endif
    #ifdef PBR_INSTANCED
    if (uInstanced) {
        if (uFadeRange.y > 0.0) {
            float d = length((uEye - iPosYaw.xyz - uOffset).xz);
            vFade = 1.0 - smoothstep(uFadeRange.x, uFadeRange.y, d);
            if ((uFadeMode == 1 && vFade <= 0.0) || (uFadeMode == 2 && vFade >= 1.0)) {
                gl_Position = vec4(0.0);
                return;
            }
        }
        float yaw = iPosYaw.w;
        if (aMaterial == 18u && (aWindowId & 1u) == 0u) {                                  
            vec2 d = normalize(uFacing.xz + vec2(1e-6, 0.0));
            yaw = atan(d.x, d.y);
            vWindowId |= uint(int(round((yaw-iPosYaw.w)/treeStep)) & 15)<<8u;
        }
        float c = cos(yaw), s = sin(yaw);
        float scale = iTintScale.w,rise=0.;
        if (aMaterial==20u && (aWindowId&0xffff0000u)==0x53440000u) pos.xz*=iTintScale.z;
        if (aMaterial == 16u && (aWindowId & 15u) == 11u) {
            vWindowId ^= (floatBitsToUint(iPosYaw.w)*0x9E3779B1u)&0x0FFFFF00u;
            pos.xz = grassScatter(pos.xz,aUv.x,vWindowId);
            pos.y *= scale * (1. - smoothstep(32.,49.,length((uEye-iPosYaw.xyz-uOffset).xz)));
            rise=grassRise(iTintScale.rb,mat2(c,-s,s,c)*pos.xz);
            pos.y+=rise;
            scale = 1.;
        }
        if (uParkedCar) {
            for (int i=0; i<uHiddenSlotCount; ++i) {
                if (distance(iPosYaw.xyz+uOffset,uHiddenSlots[i].xyz)<.4) {
                    gl_Position = vec4(2.,0.,0.,1.);
                    return;
                }
            }
            float packedTilt = scale*16777216.;
            vec2 angle = (vec2(mod(packedTilt,4096.),floor(packedTilt/4096.))-2048.)/2048.;
            vec2 c = cos(angle), s = sin(angle);
            mat2 roll = mat2(c.y,s.y,-s.y,c.y), pitch = mat2(c.x,s.x,-s.x,c.x);
            pos.xy = roll * pos.xy;
            pos.yz = pitch * pos.yz;
            scale = 1.0;
        }
        pos = bend(vec3(mat2(c, -s, s, c) * pos.xz, pos.y).xzy * scale + iPosYaw.xyz, iPosYaw.xyz,rise);
    }
    #endif
    pos = (uModel * vec4(pos, 1.0)).xyz + uOffset;
    vWorldPos = pos;
    gl_Position = uLightViewProj * vec4(pos, 1.0);
}
