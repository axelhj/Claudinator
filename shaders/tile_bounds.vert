#version 460 core
uniform mat4 uViewProj;
uniform vec3 uMin, uMax;
const int corners[36] = int[36](0,1,3, 0,3,2, 4,6,7, 4,7,5, 0,4,5, 0,5,1,
                                2,3,7, 2,7,6, 0,2,6, 0,6,4, 1,5,7, 1,7,3);
void main() {
    int c = corners[gl_VertexID];
    vec3 box = mix(uMin, uMax, bvec3((c & 1) != 0, (c & 2) != 0, (c & 4) != 0));
    gl_Position = uViewProj * vec4(box, 1.0);
}
