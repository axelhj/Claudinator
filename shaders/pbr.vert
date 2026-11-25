#version 460 core
// Vertex layout = struct Vertex in src/scene.hpp.

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;        // metres along the surface
layout(location = 3) in vec3 aColor;     // linear tint
layout(location = 4) in uint aMaterial;  // material array layer
layout(location = 5) in uint aWindowId;  // 0 = not a window

// Camera-relative rendering: positions are mesh-local; uOffset moves the mesh's origin to
// render space (world minus the render origin, which follows the camera's cell in xz; y stays
// absolute for height fog). Offsets are computed in doubles on the CPU.
uniform mat4 uViewProj;
uniform vec3 uOffset;
uniform vec3 uTint;  // debug LOD tint, 1 = off

out vec3 vWorldPos;  // render space
out vec3 vNormal;
out vec2 vUv;
out vec3 vColor;
flat out uint vMaterial;
flat out uint vWindowId;

void main() {
    vWindowId = aWindowId;
    vWorldPos = aPos + uOffset;
    vNormal = aNormal;
    vUv = aUv;
    vColor = aColor * uTint;
    vMaterial = aMaterial;
    gl_Position = uViewProj * vec4(vWorldPos, 1.0);
}
