#version 460 core
// Bakes the foliage patterns (src/materials.hpp) once: the procedural leaves of foliage.glsl at
// full detail, so drawing a leaf card or shell costs one texture fetch, not a loop of leaves.
#include "foliage.glsl"

in vec2 vNdc;

uniform int uLayer;

out vec4 oLeaf;

void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    float s;
    if (uLayer < 2) {  // shell tiles: kShellTile leaf cells across, wrapping
        vec2 q = uv * kShellTile;
        s = uLayer == 0 ? leafShell(1u, q, 0.0, 0.62, 0.26, 2u, 0.45, kShellTile)
                        : leafShell(2u, q, 0.0, 0.95, 0.07, 6u, 0.55, kShellTile);
    } else {
        int kind = (uLayer - 2) / kLeafVariants;
        uint seed = uint((uLayer - 2) % kLeafVariants) * 7919u + 13u;
        if (kind == 0) s = leafCard(seed, uv, 0.0, 7.0, 0.62, 0.26, 2u, 0.62);       // broadleaf
        else if (kind == 1) s = leafCard(seed, uv, 0.0, 8.0, 0.95, 0.07, 4u, 0.5);   // needles
        else if (kind == 2) s = leafCard(seed, uv, 0.0, 10.0, 0.55, 0.24, 2u, 0.6); // small leaves
        else s = leafCard(seed, uv, 0.0, 5.0, 0.4, 0.36, 2u, 0.5);                   // blossoms
    }
    float cover = s > 0.0 ? 1.0 : 0.0;
    oLeaf = vec4(s / 1.5, cover, 0.0, 1.0);  // r premultiplied by coverage (s is 0 outside)
}
