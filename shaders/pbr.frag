#version 460 core
// Placeholder lighting (Lambert sun + sky/ground ambient). Becomes PBR in step 1a.
#include "common.glsl"

in vec3 vNormal;
in vec3 vColor;

out vec4 oColor;

void main() {
    vec3 n = normalize(vNormal);
    float sun = max(dot(n, kSunDir), 0.0);
    vec3 ambient = mix(vec3(0.20, 0.18, 0.15), vec3(0.35, 0.45, 0.60), n.y * 0.5 + 0.5);
    vec3 lit = vColor * (kSunColor * sun + ambient);
    oColor = vec4(linearToDisplay(lit), 1.0);
}
