// GPU skinning for characters (src/skinned.hpp), shared by pbr.vert and shadow.vert.
// Each vertex has 4 joint indices and weights; the joint matrices of every character drawn
// are in one storage buffer, uJointCount per character instance (gl_InstanceID).
layout(location = 8) in uvec4 aJoints;
layout(location = 9) in vec4 aWeights;
layout(std430, binding = 0) readonly buffer SkinJoints { mat4 uJoints[]; };
layout(std430, binding = 1) readonly buffer SkinTints { vec4 uSkinTints[]; };  // per instance
uniform int uSkinBase = -1;  // first matrix of instance 0; < 0 = not skinned
uniform int uJointCount;

bool skinned() { return uSkinBase >= 0; }
vec3 skinTint() { return uSkinTints[gl_InstanceID].rgb; }  // paints Material::CarPaint parts

void skin(inout vec3 pos, inout vec3 normal) {
    int base = uSkinBase + gl_InstanceID * uJointCount;
    mat4 m = aWeights.x * uJoints[base + int(aJoints.x)] + aWeights.y * uJoints[base + int(aJoints.y)] +
             aWeights.z * uJoints[base + int(aJoints.z)] + aWeights.w * uJoints[base + int(aJoints.w)];
    pos = (m * vec4(pos, 1.0)).xyz;
    normal = normalize(mat3(m) * normal);
}
