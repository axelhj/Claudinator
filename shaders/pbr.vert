#version 460 core
// Vertex layout = struct Vertex in src/scene.hpp.

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;        // metres along the surface
layout(location = 3) in vec3 aColor;     // linear tint
layout(location = 4) in uint aMaterial;  // material array layer
layout(location = 5) in uint aWindowId;  // 0 = not a window
// Instanced plants (src/instancing.hpp, gen::Instance): xyz position, w yaw; rgb tint, w scale.
layout(location = 6) in vec4 iPosYaw;
layout(location = 7) in vec4 iTintScale;

// Camera-relative rendering: positions are mesh-local; uOffset moves the mesh's origin to
// render space (world minus the render origin, which follows the camera's cell in xz; y stays
// absolute for height fog). Offsets are computed in doubles on the CPU.
uniform mat4 uViewProj;
uniform vec3 uOffset;
uniform vec3 uTint;  // debug LOD tint, 1 = off
uniform bool uInstanced;
uniform vec3 uEye;  // camera, render space: side billboards turn to face it

out vec3 vWorldPos;  // render space
out vec3 vNormal;
out vec2 vUv;
out vec3 vColor;
flat out uint vMaterial;
flat out uint vWindowId;

void main() {
    vWindowId = aWindowId;
    vec3 pos = aPos, normal = aNormal, color = aColor;
    if (uInstanced) {
        float yaw = iPosYaw.w;
        if (aMaterial == 18u && (aWindowId & 1u) == 0u) {  // Material::Impostor, side view
            vec2 d = normalize((uEye - iPosYaw.xyz - uOffset).xz + vec2(1e-6, 0.0));
            yaw = atan(d.x, d.y);
        }
        float c = cos(yaw), s = sin(yaw);
        mat2 turn = mat2(c, -s, s, c);  // +x towards -z for positive yaw (about +y)
        float scale = iTintScale.w;
        if (aMaterial == 16u && (aWindowId & 15u) == 4u)  // grass: shrinks away 30-45 m out
            scale *= 1.0 - smoothstep(30.0, 45.0, length((uEye - iPosYaw.xyz - uOffset).xz));
        pos = vec3(turn * pos.xz, pos.y).xzy * scale + iPosYaw.xyz;
        normal = vec3(turn * normal.xz, normal.y).xzy;
        color *= iTintScale.rgb;
    }
    vWorldPos = pos + uOffset;
    vNormal = normal;
    vUv = aUv;
    vColor = color * uTint;
    vMaterial = aMaterial;
    gl_Position = uViewProj * vec4(vWorldPos, 1.0);
}
