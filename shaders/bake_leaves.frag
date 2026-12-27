#version 460 core
#include "draw.glsl"
                                                                                                
                                                                                              
#include "foliage.glsl"

layout(location = 0) in vec2 vNdc;


layout(location = 0) out vec4 oLeaf;

void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    float s;
    if (uLayer < 2) {                                                        
        vec2 q = uv * kShellTile;
        s = uLayer == 0 ? leafShell(1u, q, 0.0, 0.55, 0.24, 3u, 0.68, kShellTile)
                        : leafShell(2u, q, 0.0, 0.87, 0.094, 7u, 0.68, kShellTile);
    } else {
        int kind = (uLayer - 2) / kLeafVariants;
        uint seed = uint((uLayer - 2) % kLeafVariants) * 7919u + 13u;
        if (kind == 0) s = leafCard(seed, uv, 0.0, 7.0, 0.55, 0.24, 3u, 0.74);
        else if (kind == 1) s = leafCard(seed, uv, 0.0, 8.0, 0.87, 0.094, 7u, 0.71);
        else if (kind == 2) s = leafCard(seed, uv, 0.0, 10.0, 0.55, 0.27, 3u, 0.7);
        else if (kind == 5) s = mossCard(seed, uv, 0.0);
        else if (kind == 4 || kind == 6) s = bladesCard(seed, uv, 0.0, kind == 6);
        else s = leafCard(seed, uv, 0.0, 5.0, 0.4, 0.36, 2u, 0.5);                              
    }
    float cover = s > 0.0 ? foliageAlpha : 0.0;
    oLeaf = vec4(s * cover / 1.5, cover, 0.0, 1.0);
}
