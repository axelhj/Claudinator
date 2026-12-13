                                                                                     
                                                                                           
                                                                                 
layout(location = 8) in uvec4 aJoints;
layout(location = 9) in vec4 aWeights;
layout(std430, binding = 0) readonly buffer SkinJoints { mat4 uJoints[]; };
layout(std430, binding = 1) readonly buffer SkinTints { vec4 uSkinTints[]; };                 
uniform int uSkinBase = -1;                                                  
uniform int uJointCount;

bool skinned() { return uSkinBase >= 0; }
vec3 skinTint() { return uSkinTints[gl_InstanceID].rgb; }                                    

                                                                                               
                                                                                           
                                                                                              
                          
void skin(inout vec3 pos, inout vec3 normal, bool tyre) {
    int base = uSkinBase + gl_InstanceID * uJointCount;
    mat4 m = aWeights.x * uJoints[base + int(aJoints.x)] + aWeights.y * uJoints[base + int(aJoints.y)] +
             aWeights.z * uJoints[base + int(aJoints.z)] + aWeights.w * uJoints[base + int(aJoints.w)];
    pos = (m * vec4(pos, 1.0)).xyz;
    normal = normalize(mat3(m) * normal);
    float sag = m[0][3], rolling = m[1][3];
    if (!tyre || sag <= 0.0) return;
    vec3 hub = m[3].xyz, axle = normalize(m[0].xyz);
    float below = hub.y - pos.y;
    if (below <= rolling) return;
    float squash = (below - rolling) * 0.8;
    float side = dot(pos - hub, axle);
    pos += vec3(0.0, squash, 0.0) + axle * (side >= 0.0 ? 1.0 : -1.0) * squash * 0.35;
}
