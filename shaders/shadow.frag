#version 460 core
#include "draw.glsl"
                                                                                                 
#include "fence.glsl"
#include "foliage.glsl"
#include "impostor.glsl"
#include "lod_fade.glsl"

layout(location = 0) in vec2 vWorldXZ;
layout(location = 2) in vec2 vUv;
layout(location = 4) flat in uint vMaterial;
layout(location = 5) flat in uint vWindowId;
layout(location = 6) flat in float vFade;

layout(location = 0) out float oOpacity;

void main() {
    if ((uGroundOnly && vMaterial != 0u) || (uSkipGround && vMaterial == 0u)) discard;
    // Far road ribbons are lifted off the terrain. Use the terrain as their caster.
    if (uFarMask.z > 0 && (vMaterial == 1u || vMaterial == 30u)) discard;
    if (uFarMask.z > 0 && vMaterial == 0u) {
        // A terrain proxy hidden by a finer mesh must also be absent from the shadow map.
        vec2 sampleAt = farCoveragePosition(vWorldXZ, true);
        if (nearCellCoversGround(nearCellCoverage(sampleAt)) ||
            farTileOpacity(sampleAt + uRenderOrigin, true) <= 0.0) discard;
    }
    float opacity = lodOpacity(vFade) * uCellOpacity;
    if (opacity <= 0.001) discard;
    if (vMaterial == 29u || vMaterial == 33u) discard;                                                
    if (vMaterial == kFenceMaterial && fenceOpacity(vWindowId, vUv) < 0.5) discard;
    if (vMaterial == kLeavesMaterial && !foliageShadowKeep(vWindowId, vUv)) discard;
    vec4 albedo;
    if (vMaterial == kImpostorMaterial && !impostorKeep(vWindowId, vUv, albedo)) discard;
    oOpacity = opacity;
}
