#version 460 core
// Smoke and fire (particle_pass.cpp): each particle is a camera-facing quad, 6 vertices,
// expanded from a storage buffer of two vec4: centre (render space) and size (m); kind
// (0 smoke, 1 fire, 2 impact), fade (0 .. 1 of its life), shade, a seed.

layout(std430, binding = 0) readonly buffer Particles { vec4 parts[]; };
uniform mat4 uViewProj;
uniform vec3 uRight, uUp;

out vec2 vUv;  // -1 .. 1 across the quad
out vec3 vWorldPos;
flat out vec4 vInfo;

void main() {
    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    int i = gl_VertexID / 6;
    vec4 a = parts[i * 2];
    vInfo = parts[i * 2 + 1];
    vUv = corners[gl_VertexID % 6];
    // Turned a little each (the seed), so puffs do not all look alike.
    float t = vInfo.w + vInfo.y * 0.8;
    vec2 c = mat2(cos(t), sin(t), -sin(t), cos(t)) * vUv;
    vWorldPos = a.xyz + (uRight * c.x + uUp * c.y) * (0.5 * a.w);
    gl_Position = uViewProj * vec4(vWorldPos, 1.0);
}
