// Tree billboards (Material::Impostor, src/gen/plants.hpp): uv 0..1 across the quad, windowId
// = the impostor layer baked by src/impostors.cpp (even = side view, odd = top view). Coverage
// below the threshold is cut out; the threshold drops on coarser mips, where averaging thins
// the crown. Albedo is stored premultiplied by coverage.

const uint kImpostorMaterial = 18u;  // Material::Impostor in src/material_id.hpp

layout(binding = 6) uniform sampler2DArray uImpostorAlbedo;  // rgb albedo, a coverage
layout(binding = 7) uniform sampler2DArray uImpostorNormal;  // view-space normal

bool impostorKeep(uint layer, vec2 uv, out vec4 albedo) {
    albedo = texture(uImpostorAlbedo, vec3(uv, float(layer)));
    albedo.rgb /= max(albedo.a, 1e-3);
    float lod = textureQueryLod(uImpostorAlbedo, uv).x;
    return albedo.a >= max(0.5 - 0.05 * lod, 0.38);
}

// Seen from the side the level top-view quad is a plate, seen from above the side quad is a
// sliver: fade each out (dithered) by how steeply `view` (towards the eye) looks down. The top
// view never shows from below.
bool impostorFacing(uint layer, vec3 view, float dither) {
    return (layer & 1u) == 0u ? smoothstep(0.75, 0.95, abs(view.y)) <= dither
                              : smoothstep(0.35, 0.6, view.y) > dither;
}
