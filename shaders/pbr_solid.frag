#version 460 core
// pbr.frag for opaque draws (trees but palms, parked cars, when not fading): depth is tested
// before shading, so hidden fragments cost nothing. A discard anywhere in a shader otherwise
// makes the GPU shade every fragment first (plants were 2-3x dearer). Nothing drawn with it
// may discard: its depth is written anyway.
layout(early_fragment_tests) in;
#include "pbr.frag"
