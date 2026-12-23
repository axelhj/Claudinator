// Set 0 holds samplers. Set 1 holds storage buffers, daylight and per-draw data.
// Keep the layout identical across stages, including passes that use only a subset.
const int kCascades = 2;
const int kFenceHoles = 48;
const int kWaves = 20;

#ifdef VULKAN
#define vertexIndex gl_VertexIndex
#define instanceIndex gl_InstanceIndex
#define BUFFER_SET set = 1,
#define PARAM
#define INITIAL(value)
layout(std140, set = 1, binding = 8) uniform Draw {
#else
#define vertexIndex gl_VertexID
#define instanceIndex gl_InstanceID
#define BUFFER_SET
#define PARAM uniform
#define INITIAL(value) = value
#endif
PARAM bool uAlphaPass INITIAL(false);
PARAM bool uGroundBackup INITIAL(false);
PARAM bool uGroundOnly INITIAL(false);
PARAM bool uInstanced;
PARAM bool uMidTree INITIAL(false);
PARAM bool uSkipGround INITIAL(false);
PARAM float uCellOpacity INITIAL(1.0);
PARAM float uChopTotal;
PARAM float uCloudTime;
PARAM float uFade;
PARAM float uFarOpacity INITIAL(1.0);
PARAM float uShadowFar[kCascades];
PARAM float uShadowSlack INITIAL(0.0);
PARAM float uShadowTexel[kCascades];
PARAM float uSwellPhase[4];
PARAM float uTime;
PARAM int uAlphaPhase INITIAL(0);
PARAM int uBendCount;
PARAM int uFace;
PARAM int uFadeMode;
PARAM int uFarTileLevel INITIAL(-1);
PARAM int uFenceHoleCount;
PARAM int uJointCount;
PARAM int uLayer;
PARAM int uMaterial;
PARAM int uParkAtlasLayers;
PARAM int uSize;
PARAM int uSkinBase INITIAL(-1);
PARAM int uTransitionSide INITIAL(-1);
PARAM int uWakeCount;
PARAM ivec2 uFarTileOrigins[4];
PARAM ivec3 uFarMask INITIAL(ivec3(0));
PARAM mat3 uBakeView;
PARAM mat4 uInvViewProj;
PARAM mat4 uLightViewProj;
PARAM mat4 uShadowMatrix[kCascades];
PARAM mat4 uViewProj;
PARAM uint uDebugOff;
PARAM vec2 uBendBy[8];
PARAM vec2 uFadeRange;
PARAM vec2 uHealth;
PARAM vec2 uNearFar;
PARAM vec2 uNearTreeFade;
PARAM vec2 uPlantVisibility;
PARAM vec2 uRenderOrigin;
PARAM vec2 uWakeData[16];
PARAM vec3 uCameraForward;
PARAM vec3 uCameraPos;
PARAM vec3 uEye;
PARAM vec3 uFacing;
PARAM vec3 uMax;
PARAM vec3 uMin;
PARAM vec3 uOffset;
PARAM vec3 uRight;
PARAM vec3 uSkySH[9];
PARAM vec3 uTint;
PARAM vec3 uUp;
PARAM vec4 uBendAt[8];
PARAM vec4 uChop[kWaves];
PARAM vec4 uFenceHoles[2 * kFenceHoles];
PARAM vec4 uInteriorDoor;
PARAM vec4 uInteriorPlane;
PARAM vec4 uSwell[4];
PARAM vec4 uWakeBounds;
PARAM vec4 uWake[16];
#ifdef VULKAN
};
#endif
#undef INITIAL
#undef PARAM
