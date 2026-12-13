#version 460 core
#include "foliage.glsl"
#include "lod_fade.glsl"
in vec3 vWorldPos;
uniform vec2 uRenderOrigin;
layout(location = 0) out vec4 oColor;
#include "alpha.glsl"
uniform vec3 uTestColor;
uniform float uTestOpacity;
uniform int uTestPhase;
uniform bool uTestFar;
void main() {
  oColor = vec4(uTestColor, 1);
  fragmentAlpha = uTestOpacity;
  fragmentPhase = uTestPhase;
  if (uTestFar) {
    fragmentAlpha = farTileOpacity(vec2(0), false);
    fragmentPhase = transitionPhase();
  }
  alphaOutput();
}
