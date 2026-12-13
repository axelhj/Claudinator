#version 460 core
                                                                                              
                                                                                          
#include "common.glsl"
#include "clouds.glsl"

in vec2 vNdc;

uniform int uFace;                           
uniform vec3 uEye;                                            
uniform float uCloudTime;

out vec4 oColor;

                                                                               
vec3 faceDir(int face, float u, float v) {
    switch (face) {
        case 0: return vec3(1.0, -v, -u);
        case 1: return vec3(-1.0, -v, u);
        case 2: return vec3(u, 1.0, v);
        case 3: return vec3(u, -1.0, -v);
        case 4: return vec3(u, -v, 1.0);
        default: return vec3(-u, -v, -1.0);
    }
}

void main() {
    vec3 dir = normalize(faceDir(uFace, vNdc.x, vNdc.y));
    if (dir.y < 0.0) {
        oColor = vec4(groundRadiance(), 1.0);
        return;
    }
    vec3 sky = skyRadiance(dir);
    vec4 clouds = marchClouds(uEye, dir, uCloudTime, 0.5, 1e9);                   
    oColor = vec4(sky * clouds.a + clouds.rgb, 1.0);
}
