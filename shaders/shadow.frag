#version 460 core
                                                                                                 
#include "fence.glsl"
#include "foliage.glsl"
#include "impostor.glsl"
#include "lod_fade.glsl"

in vec2 vUv;
flat in uint vMaterial;
flat in uint vWindowId;
flat in float vFade;

void main() {
    if (!lodFadeKeep(vFade)) discard;
    if (vMaterial == 29u || vMaterial == 33u) discard;                                                
    if (vMaterial == kFenceMaterial && !fenceKeep(vWindowId, vUv)) discard;
    if (vMaterial == kLeavesMaterial && !foliageShadowKeep(vWindowId, vUv)) discard;
    vec4 albedo;
    if (vMaterial == kImpostorMaterial && !impostorKeep(vWindowId, vUv, albedo)) discard;
}
