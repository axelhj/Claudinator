#version 460 core
uniform float uTestDepth;
uniform uint uTestId;
out vec3 vWorldPos;
flat out uint vTransitionId;
void main() {
  vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
  gl_Position = vec4(p, uTestDepth, 1);
  vWorldPos = vec3(0);
  vTransitionId = uTestId;
}
