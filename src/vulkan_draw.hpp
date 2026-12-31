#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace vk {

inline constexpr std::uint32_t kDrawSet = 1;
inline constexpr std::uint32_t kDrawBinding = 8;

template<class T>
struct alignas(16) Std140Element {
    T value{};
};

template<class T, std::size_t N>
using Std140Array = std::array<Std140Element<T>, N>;

struct alignas(16) DrawUniforms {
    static constexpr int kCascades = 2;
    static constexpr int kFenceHoles = 48;
    static constexpr int kWaves = 20;

    using Std140_bool = std::uint32_t;
    using Std140_float = float;
    using Std140_int = std::int32_t;
    using Std140_uint = std::uint32_t;
    using Std140_ivec2 = glm::ivec2;
    using Std140_ivec3 = glm::ivec3;
    using Std140_vec2 = glm::vec2;
    using Std140_vec3 = glm::vec3;
    using Std140_vec4 = glm::vec4;
    using Std140_mat3 = Std140Array<glm::vec3, 3>;
    using Std140_mat4 = glm::mat4;

    static constexpr std::size_t align_bool = 4;
    static constexpr std::size_t align_float = 4;
    static constexpr std::size_t align_int = 4;
    static constexpr std::size_t align_uint = 4;
    static constexpr std::size_t align_ivec2 = 8;
    static constexpr std::size_t align_ivec3 = 16;
    static constexpr std::size_t align_vec2 = 8;
    static constexpr std::size_t align_vec3 = 16;
    static constexpr std::size_t align_vec4 = 16;
    static constexpr std::size_t align_mat3 = 16;
    static constexpr std::size_t align_mat4 = 16;

    using ivec3 = glm::ivec3;
#define DRAW_VALUE(Type, Name) alignas(align_##Type) Std140_##Type Name{};
#define DRAW_DEFAULT(Type, Name, Value) alignas(align_##Type) Std140_##Type Name{Value};
#define DRAW_ARRAY(Type, Name, Size) alignas(16) Std140Array<Std140_##Type, Size> Name{};
#include "../shaders/draw_members.glsl"
#undef DRAW_ARRAY
#undef DRAW_DEFAULT
#undef DRAW_VALUE
};

// The optional arrays are read only up to the corresponding count.
// Keep the full descriptor range and alignment, but skip untouched suffixes
// in the per-draw upload. Ocean shaders always use the full block.
inline std::size_t sceneDrawBytes(const DrawUniforms& draw) {
    if (draw.uFenceHoleCount) return offsetof(DrawUniforms, uSwellPhase);
    if (draw.uOpeningCount) return offsetof(DrawUniforms, uFenceHoles);
    if (draw.uHiddenSlotCount) return offsetof(DrawUniforms, uOpenings);
    if (draw.uTrackCount) return offsetof(DrawUniforms, uHiddenSlots);
    if (draw.uAtlasBatch) return offsetof(DrawUniforms, uTrackAt);
    return offsetof(DrawUniforms, uAtlasFrames);
}

static_assert(sizeof(glm::vec3) == 12);
static_assert(sizeof(glm::mat4) == 64);
static_assert(sizeof(DrawUniforms::Std140_mat3) == 48);
static_assert(std::is_standard_layout_v<DrawUniforms>);

}
