#version 460 core
#include "draw.glsl"
                                                                           
#include "sea_swell.glsl"


const int kSide = 32, kHalf = kSide / 2;
layout(location = 0) out vec3 vWorldPos;

float elevation(vec2 p) {
    vec2 delta = p - uCameraPos.xz;
    float fade = swellFade(delta);
    if (fade <= 0.0) return 0.0;
    return fade * swellHeight(p, length(delta));
}

void main() {
    int level = instanceIndex;
    if (level == uOceanRing.length()) {
        int side = vertexIndex / 6;
        const vec2 edge[4] = vec2[](vec2(-1, -1), vec2(-1, 1), vec2(1, 1), vec2(1, -1));
        int v = vertexIndex % 6;
        vec2 corner = edge[side];
        if (v == 1 || v >= 4) corner = edge[(side + 1) % 4];
        float radius = v < 2 || v == 4 ? 1100000.0 : float(kHalf << (level - 1));
        vec2 local = uOceanRing[level - 1].xy + corner * radius;
        vWorldPos = vec3(local.x, 0.0, local.y);
        gl_Position = uViewProj * vec4(vWorldPos, 1.0);
        return;
    }
    const ivec2 corners[6] = ivec2[](ivec2(0, 0), ivec2(0, 1), ivec2(1, 0),
                                     ivec2(1, 0), ivec2(0, 1), ivec2(1, 1));
    int quad = vertexIndex / 6;
    ivec2 cell = ivec2(quad % kSide, quad / kSide) - kHalf;
    ivec2 hole = cell - ivec2(uOceanRing[level].zw);
    if (level > 0 && all(greaterThanEqual(hole, ivec2(-kHalf / 2))) &&
        all(lessThan(hole, ivec2(kHalf / 2)))) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        vWorldPos = vec3(0.0);
        return;
    }
    ivec2 node = cell + corners[vertexIndex % 6];
    float spacing = float(1 << level);
    vec2 p = uOceanRing[level].xy + vec2(node) * spacing;
    float y = elevation(p);
    // Morph onto the parent triangle before this row changes ownership.
    // Odd/odd samples sit on the shared hypotenuse of the two triangles.
    vec2 dist = abs(p-uCameraPos.xz)/spacing;
    float blend = smoothstep(10.0, 14.0, max(dist.x,dist.y));
    ivec2 odd = node & ivec2(1);
    if (blend > 0.0 && any(notEqual(odd,ivec2(0)))) {
        vec2 d = vec2(odd.x,-odd.y)*spacing;
        y = mix(y, .5*(elevation(p-d)+elevation(p+d)), blend);
    }
    vWorldPos = vec3(p.x, y, p.y);
    gl_Position = uViewProj * vec4(vWorldPos, 1.0);
}
