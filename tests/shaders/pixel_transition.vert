#version 460 core
#include "draw.glsl"
uniform float uTestDepth;
uniform uint uTestId;
layout(location = 0) out vec3 vWorldPos;
layout(location = 8) flat out uint vTransitionId;
void main() {
  vec2 p = vec2((vertexIndex << 1) & 2, vertexIndex & 2) * 2.0 - 1.0;
  gl_Position = vec4(p, uTestDepth, 1);
  vWorldPos = vec3(0);
  vTransitionId = uTestId;
}
