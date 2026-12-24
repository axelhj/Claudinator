// Set 0 holds samplers. Set 1 holds storage buffers, daylight and per-draw data.
// Keep the layout identical across stages, including passes that use only a subset.
const int kCascades = 2;
const int kFenceHoles = 48;
const int kWaves = 20;

#define vertexIndex gl_VertexIndex
#define instanceIndex gl_InstanceIndex
#define BUFFER_SET set = 1,
layout(std140, set = 1, binding = 8) uniform Draw {
#define DRAW_VALUE(Type, Name) Type Name;
#define DRAW_DEFAULT(Type, Name, Value) Type Name;
#define DRAW_ARRAY(Type, Name, Size) Type Name[Size];
#include "draw_members.glsl"
#undef DRAW_ARRAY
#undef DRAW_DEFAULT
#undef DRAW_VALUE
};
