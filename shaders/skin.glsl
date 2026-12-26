                                                                                     
                                                                                           
                                                                                 
layout(location = 8) in uvec4 aJoints;
layout(location = 9) in vec4 aWeights;
layout(BUFFER_SET std430, binding = 0) readonly buffer SkinJoints { mat4 uJoints[]; };
#ifndef PBR_CHARACTER_SKIN
layout(BUFFER_SET std430, binding = 1) readonly buffer SkinTints { vec4 uSkinTints[]; };
vec3 skinTint() { return uSkinTints[instanceIndex].rgb; }
#endif

bool skinned() { return uSkinBase >= 0; }

                                                                                               
                                                                                           
                                                                                              
                          
void skin(inout vec3 pos, inout vec3 normal, bool tyre) {
    int base = uSkinBase + instanceIndex * uJointCount;
    mat4 m = aWeights.x * uJoints[base + int(aJoints.x)] + aWeights.y * uJoints[base + int(aJoints.y)] +
             aWeights.z * uJoints[base + int(aJoints.z)] + aWeights.w * uJoints[base + int(aJoints.w)];
    pos = (m * vec4(pos, 1.0)).xyz;
    normal = normalize(mat3(m) * normal);
#ifdef PBR_CHARACTER_SKIN
    // Restore some thickness where a blended joint compresses and gather
    // the cloth along the bend in both lighting and shadow passes.
    uint material = aNormalMaterial >> 24;
    if (material >= 22u && material <= 24u && aWeights.y > 0.0) {
        float bend = clamp(2.4 * (1.0 - dot(m[1].xyz, m[1].xyz)), 0.0, 1.0);
        float fold = 104.0 * aPos.y + 32.0 * aPos.z + 18.0 * aPos.x;
        pos += normal * bend * (.008 + .004 * cos(fold));
        normal = normalize(normal + m[1].xyz * (.35 * bend * sin(fold)));
    }
#endif
    float sag = m[0][3], rolling = m[1][3];
    if (!tyre || sag <= 0.0) return;
    vec3 hub = m[3].xyz, axle = normalize(m[0].xyz);
    float below = hub.y - pos.y;
    if (below <= rolling) return;
    float squash = (below - rolling) * 0.8;
    float side = dot(pos - hub, axle);
    pos += vec3(0.0, squash, 0.0) + axle * (side >= 0.0 ? 1.0 : -1.0) * squash * 0.35;
}
