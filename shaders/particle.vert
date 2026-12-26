#version 460 core
#include "draw.glsl"
                                                                                         
                                                                                       
                                                                         

layout(location = 0) in vec4 aPositionSize;
layout(location = 1) in vec4 aKindFadeShadePhase;

layout(location = 2) out vec2 vUv;
layout(location = 0) out vec3 vWorldPos;
layout(location = 9) flat out vec4 vInfo;
layout(location = 10) flat out float vRadius;

void main() {
    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec4 a = aPositionSize;
    vInfo = aKindFadeShadePhase;
    vRadius = .5 * a.w;
    vUv = corners[vertexIndex % 6];
                                                                       
    float t = vInfo.w + vInfo.y * 0.8;
    vec2 c = mat2(cos(t), sin(t), -sin(t), cos(t)) * vUv;
    vWorldPos = a.xyz + (uRight * c.x + uUp * c.y) * (0.5 * a.w);
    gl_Position = uViewProj * vec4(vWorldPos, 1.0);
}
