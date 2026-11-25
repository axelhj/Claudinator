#version 460 core
// Depth only: the rasteriser stores depth; cut-out fence panels drop their holes.
#include "fence.glsl"

in vec2 vUv;
flat in uint vMaterial;
flat in uint vWindowId;

void main() {
    if (vMaterial == kFenceMaterial && !fenceKeep(vWindowId, vUv)) discard;
}
