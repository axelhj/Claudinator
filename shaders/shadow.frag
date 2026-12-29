#version 460 core
#include "draw.glsl"
                                                                                                 
#include "fence.glsl"
#include "foliage.glsl"
#include "impostor.glsl"
#include "lod_fade.glsl"

layout(location = 0) in vec3 vWorldPos;
layout(location = 2) in vec2 vUv;
layout(location = 4) flat in uint vMaterial;
layout(location = 5) flat in uint vWindowId;
layout(location = 6) flat in float vFade;

layout(location = 0) out float oOpacity;

void main() {
    if ((uGroundOnly && vMaterial != 0u) || (uSkipGround && vMaterial == 0u)) discard;

    if (uFarMask.z > 0 && (vMaterial == 1u || vMaterial == 30u)) discard;
    if (uFarMask.z > 0 && vMaterial == 0u) {

        vec2 sampleAt = farCoveragePosition(vWorldPos.xz, true);
        if (nearCellCoversGround(nearCellCoverage(sampleAt)) ||
            farTileOpacity(sampleAt + uRenderOrigin, true) <= 0.0) discard;
    }
    float opacity = lodOpacity(vFade) * uCellOpacity;
    if (opacity <= 0.001) discard;
    if (vMaterial == 29u || vMaterial == 33u) discard;                                                
    if (vMaterial == kFenceMaterial && (fenceOpacity(vWindowId, vUv) < 0.5 || fenceHole(vWindowId, vWorldPos))) discard;
    if (vMaterial == kLeavesMaterial && !foliageShadowKeep(vWindowId, vUv)) discard;
    vec4 albedo;
    if (vMaterial == kImpostorMaterial && !impostorKeep(vWindowId, vUv, albedo)) discard;
    oOpacity = opacity;
}
