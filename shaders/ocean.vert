#version 460 core
// Nested sea grids follow the camera. The outer rings keep a flat horizon.
#include "sea_swell.glsl"

uniform mat4 uViewProj;
uniform vec3 uCameraPos;
uniform vec2 uRenderOrigin;

const int kSide = 32, kHalf = kSide / 2;
out vec3 vWorldPos;  // render space

float elevation(vec2 local) {
    float fade = swellFade(local);
    if (fade <= 0.0) return 0.0;
    return fade * swellHeight(uRenderOrigin + (uCameraPos.xz + local));
}

void main() {
    int level = gl_InstanceID;
    if (level == 4) {
        // The swell is already flat at the edge of the last grid. Four flat strips reach the horizon.
        int side = gl_VertexID / 6;
        if (side >= 4) {
            gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
            vWorldPos = vec3(0.0);
            return;
        }
        const vec2 edge[4] = vec2[](vec2(-1, -1), vec2(-1, 1), vec2(1, 1), vec2(1, -1));
        int v = gl_VertexID % 6;
        vec2 corner = edge[side];
        if (v == 1 || v >= 4) corner = edge[(side + 1) % 4];
        float radius = v < 2 || v == 4 ? 1100000.0 : 1600.0;
        vec2 local = uCameraPos.xz + corner * radius;
        vWorldPos = vec3(local.x, 0.0, local.y);
        gl_Position = uViewProj * vec4(vWorldPos, 1.0);
        return;
    }
    const ivec2 corners[6] = ivec2[](ivec2(0, 0), ivec2(0, 1), ivec2(1, 0),
                                     ivec2(1, 0), ivec2(0, 1), ivec2(1, 1));
    int quad = gl_VertexID / 6;
    ivec2 cell = ivec2(quad % kSide, quad / kSide) - kHalf;
    if (level > 0 && all(greaterThanEqual(cell, ivec2(-kHalf / 2))) &&
        all(lessThan(cell, ivec2(kHalf / 2)))) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        vWorldPos = vec3(0.0);
        return;
    }
    ivec2 node = cell + corners[gl_VertexID % 6];
    float step = 12.5 * float(1 << level);
    vec2 local = vec2(node) * step;
    float y = elevation(local);
    // Outer edges must be linear between the neighbour's coarser samples.
    if (abs(node.x) == kHalf && (abs(node.y) & 1) != 0)
        y = 0.5 * (elevation(local - vec2(0.0, step)) + elevation(local + vec2(0.0, step)));
    if (abs(node.y) == kHalf && (abs(node.x) & 1) != 0)
        y = 0.5 * (elevation(local - vec2(step, 0.0)) + elevation(local + vec2(step, 0.0)));
    vWorldPos = vec3(uCameraPos.x + local.x, y, uCameraPos.z + local.y);
    gl_Position = uViewProj * vec4(vWorldPos, 1.0);
}
