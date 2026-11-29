#version 460 core
// pbr.frag with depth tested before shading, so hidden fragments cost nothing (a discard
// anywhere in a shader otherwise makes the GPU shade every fragment first). Used for the opaque
// parts of plants (nothing drawn so may discard: its depth is written anyway) and, with depth
// writes off and an equal test, for the cut-out plants after their depth pre-pass
// (pbr_depth.frag), where the discards repeat the pre-pass's and change nothing.
layout(early_fragment_tests) in;
#define EARLY_DEPTH
#include "pbr.frag"
