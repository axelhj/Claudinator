#version 460 core
// pbr.frag's cut-outs alone (leaf cards, shells, fronds), writing depth only: the pre-pass of
// the cut-out plants (Renderer::drawMeshes). Their shading pass then tests depth equal before
// shading (pbr_solid.frag), so overlapping leaves are lit once per pixel, not once per layer.
#define DEPTH_ONLY
#include "pbr.frag"
