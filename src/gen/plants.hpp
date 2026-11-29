// Plants (pure, no GL): trees, bushes and grass are instanced. Every plant model has one mesh
// per LOD (model space, standing on the origin, up = +y), built once; a cell carries only its
// instances (position, yaw, scale, tint), sorted into groups of one model in one 64 m chunk so
// the renderer draws each group with one instanced call and culls it by its box.
#pragma once

#include "scene.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace gen {

enum class Model : std::uint8_t {
    // Trees (gen/tree.hpp)
    BroadleafA, BroadleafB, BroadleafC,
    LiveOakA, LiveOakB,
    PalmA, PalmB, PalmC,
    PineA, PineB, PineC,
    // Bushes and shrubs (gen/bush.hpp), only drawn near
    BushA, BushB, BushC,
    AzaleaA, AzaleaB,
    PalmettoA, PalmettoB,
    // Grass tufts (gen/grass.hpp), only drawn within kGrassFar
    GrassA, GrassB,
    // Crops on the field rows (gen/field_mesh.hpp), drawn like grass: stalks (wheat, hay), heads (greens)
    CropStalks, CropHead,
    // Parked cars (gen/car.hpp, gen/parking.hpp): not plants, but streamed and drawn the same way
    Sedan, Coupe, Suv, Van, BoxVan, Taxi,
    // Street furniture, drawn the same way: benches on wide sidewalks and in parks (vegetation)
    Bench,
    Count
};
inline constexpr int kModelCount = int(Model::Count);
inline constexpr int kFirstBush = int(Model::BushA);
inline constexpr int kPlantLods = 3;  // plant meshes for cell LODs 0, 1 and 2 (trees alone at 2)
inline constexpr double kPlantChunk = 64.0;  // m; instances are grouped per chunk for culling
// The renderer draws a group's LOD 0 mesh only when the camera is within this of the group's
// box (and its cell is at LOD 0); further away the LOD 1 mesh, so bushes vanish there.
inline constexpr float kPlantNear = 120.0f;
// In the shadow passes trees switch to their billboard (turned to the sun) already this far
// from the camera: full meshes in both cascades cost more than their shadows show.
inline constexpr float kShadowNear = 40.0f;
// Each switch is a dither fade over ± this distance (per instance, lod_fade.glsl).
inline constexpr float kPlantFade = 10.0f, kShadowFade = 4.0f;

// The model's mesh at `lod` (0 near .. kPlantLods - 1); empty = not drawn at that LOD. LOD 2
// (cells past 1 km) has trees alone, each an opaque 18-triangle blob on a trunk spanning its
// crown (no shadows). A palm's LOD 1 is a billboard (Material::Impostor): a vertical quad
// showing its side impostor, which
// pbr.vert turns to face the camera (shadow.vert: the sun), and a level quad at
// kImpostorTopAt of its height showing its top impostor. (Crossed quads showed the crown twice,
// side by side, from most angles.)
std::vector<Vertex> plantMesh(Model m, int lod);
inline bool hasImpostor(Model m) { return int(m) < kFirstBush; }
// What an impostor image covers (from the LOD 0 mesh): the side view x in [-radius, radius]
// and y in [bottom, top]; the top view x and z in [-radius, radius] (image up = -z).
// Layers: side = 2 * model, top = 2 * model + 1.
struct ImpostorFrame {
    float radius = 1.0f, bottom = 0.0f, top = 1.0f;
};
ImpostorFrame impostorFrame(const std::vector<Vertex>& lod0);
// A tree's crown radius at scale 1 (its impostor frame's; built once, thread-safe); 0 for the
// rest.
float crownRadius(Model m);
inline constexpr float kImpostorTopAt = 0.62f;
// Cut-out faces (leaf cards, fronds, moss, blades, billboards: their shaders discard). The
// renderer splits every model mesh into its opaque part (early depth tests) and these.
inline bool isCutout(const Vertex& v) {
    return (v.material == std::uint32_t(Material::Leaves) && (v.windowId & 15u) != 0u) ||
           v.material == std::uint32_t(Material::Impostor);
}
// False for models too small to matter in the sun shadow maps (grass).
bool castsShadow(Model m);
inline constexpr float kGrassFar = 45.0f;  // m; grass is not drawn further away
inline bool isGrass(Model m) { return m >= Model::GrassA && m <= Model::CropHead; }  // and crops

// What a generator places: a model at a cell-local position.
struct Plant {
    Model model = Model::BroadleafA;
    glm::vec3 pos{0.0f};  // cell-local base (y absolute)
    float yaw = 0.0f;     // radians about +y
    float scale = 1.0f;
    glm::vec3 tint{1.0f};  // multiplies the model's vertex colours
};

// GPU layout (attributes 6 and 7 in pbr.vert, divisor 1).
struct Instance {
    glm::vec3 pos;
    float yaw;
    glm::vec3 tint;
    float scale;
};
static_assert(sizeof(Instance) == 32);

// A run of instances of one model in one chunk: [first, first + count) of Instances::data.
struct InstanceGroup {
    Model model = Model::BroadleafA;
    std::uint32_t first = 0, count = 0;
    glm::vec3 lo{0.0f}, hi{0.0f};  // box of the instance positions (cell-local)
    float maxScale = 0.0f;
};

struct Instances {
    std::vector<Instance> data;
    std::vector<InstanceGroup> groups;
    bool empty() const { return data.empty(); }
    std::size_t bytes() const { return data.size() * sizeof(Instance); }
};

// Sorts the plants by (model, chunk) and packs them; the order is deterministic.
Instances packPlants(std::vector<Plant> plants);

}  // namespace gen
