#version 460 core
#include "draw.glsl"
                                                                                             
                                                                                  
#include "common.glsl"
#include "foliage.glsl"

layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) in vec3 vColor;
layout(location = 4) flat in uint vMaterial;
layout(location = 5) flat in uint vWindowId;

layout(binding = 3) uniform sampler2DArray uAlbedo;

layout(location = 0) out vec4 oAlbedo;


void main() {
    bool leaf = vMaterial == kLeavesMaterial;
    bool moss = leaf && (vWindowId & 15u) == 5u;
    float shade = leaf ? foliageLeaf(vWindowId, vUv) : 1.0;
    if (shade <= 0.0 || foliageAlpha < 0.5) discard;

    vec3 pigment = moss ? vec3(.61) : leaf ? kCanopyPigment : vec3(0.24, 0.18, 0.12);
    vec3 n = normalize(vNormal);
    vec3 local = uBakeView*n;
    float sky = smoothstep(-.55,.85,n.y);
    // Warm sky-facing leaves and cool, occluded interiors. Lateral detail
    // follows the local surface, independently of the camera-facing quad.
    vec3 light = mix(vec3(.23,.33,.41),vec3(.84,.98,.79),sky);
    light *= .82+.21*abs(local.z);
    if (!leaf) {
        float grain = .5+.5*sin(vUv.x*63.+1.8*sin(vUv.y*8.));
        light = vec3(.51+.31*grain+.21*abs(local.z));
    }
    oAlbedo = vec4(vColor*pigment*shade*light,1.);
}
