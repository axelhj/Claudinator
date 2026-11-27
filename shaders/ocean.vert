#version 460 core
// The sea: one flat quad at y = 0 centred under the camera, big enough to reach the far plane
// (Camera::far, at most 50 km) in every direction. No vertex buffer: corners come from gl_VertexID (two triangles).

uniform mat4 uViewProj;
uniform vec3 uCameraPos;  // render space
const float kRadius = 50000.0;

out vec3 vWorldPos;  // render space

void main() {
    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(-1, 1), vec2(1, -1),
                                   vec2(1, -1), vec2(-1, 1), vec2(1, 1));
    vec2 c = corners[gl_VertexID] * kRadius + uCameraPos.xz;
    vWorldPos = vec3(c.x, 0.0, c.y);
    gl_Position = uViewProj * vec4(vWorldPos, 1.0);
}
