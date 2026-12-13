#version 460 core
                                                                                                 
#include "fence.glsl"
#include "foliage.glsl"
#include "impostor.glsl"
#include "lod_fade.glsl"

in vec2 vUv;
flat in uint vMaterial;
flat in uint vWindowId;
flat in float vFade;

layout(location = 0) out float oOpacity;
uniform bool uGroundOnly = false;
uniform bool uSkipGround = false;

void main() {
    if ((uGroundOnly && vMaterial != 0u) || (uSkipGround && vMaterial == 0u)) discard;
    float opacity = lodOpacity(vFade) * uCellOpacity;
    if (opacity <= 0.001) discard;
    if (vMaterial == 29u || vMaterial == 33u) discard;                                                
    if (vMaterial == kFenceMaterial && fenceOpacity(vWindowId, vUv) < 0.5) discard;
    if (vMaterial == kLeavesMaterial && !foliageShadowKeep(vWindowId, vUv)) discard;
    vec4 albedo;
    if (vMaterial == kImpostorMaterial && !impostorKeep(vWindowId, vUv, albedo)) discard;
    oOpacity = opacity;
}
