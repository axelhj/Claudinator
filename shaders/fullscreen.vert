#version 460 core
// One triangle covering the screen; draw with glDrawArrays(GL_TRIANGLES, 0, 3) and no
// vertex attributes. vNdc is the pixel's position in normalized device coordinates.

out vec2 vNdc;

void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    vNdc = p;
    gl_Position = vec4(p, 0.0, 1.0);
}
