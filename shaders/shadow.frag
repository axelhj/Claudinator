#version 460 core
// Depth only: the rasteriser stores depth; cut-out fence panels and leaf cards drop their holes.
#include "fence.glsl"
#include "foliage.glsl"
#include "impostor.glsl"

in vec2 vUv;
flat in uint vMaterial;
flat in uint vWindowId;

void main() {
    if (vMaterial == kFenceMaterial && !fenceKeep(vWindowId, vUv)) discard;
    if (vMaterial == kLeavesMaterial && foliageLeaf(vWindowId, vUv) <= 0.0) discard;
    vec4 albedo;
    if (vMaterial == kImpostorMaterial && !impostorKeep(vWindowId, vUv, albedo)) discard;
}
