// Collision geometry of one cell (pure, thread-safe), for the physics world near the player.
// The ground is the LOD0 terrain and road triangles themselves, so the player stands exactly on
// what is drawn (kerbs included); buildings are boxes round their main body, from the footing
// to the top of the roof, and a Victorian's porch is boxes of its own (deck, steps, posts,
// rails: each riser under the player's step-up, so the deck is walkable and the rails block).
// The parked cars (gen/parking.hpp) come along: they become movable bodies (cars.hpp). Hedges and
// walls are boxes too; cut-out fence panels become loose boards (fences.hpp); tree trunks and
// bushes are upright cylinders.
#pragma once

#include "gen/fence.hpp"
#include "gen/plants.hpp"
#include "gen/placement.hpp"
#include "grid.hpp"
#include "plan.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace gen {

struct ColliderBox {
    glm::vec3 centre{0.0f};  // cell-local xz, absolute y
    glm::vec3 half{0.0f};    // half extents along (right, up, forward)
    glm::vec2 forward{0.0f, 1.0f};  // the box's +z in the world (unit xz)
};

struct ColliderPost {
    glm::vec3 base{0.0f};  // cell-local, y absolute
    float radius = 0.3f, height = 3.0f;
};

struct CellColliders {
    grid::CellCoord cell;
    std::vector<glm::vec3> triangles;  // cell-local xz, absolute y; 3 per triangle
    std::vector<ColliderBox> boxes;
    std::vector<Placement> buildings;  // the first boxes correspond to these placements
    std::vector<Plant> cars;  // parked, cell-local
    std::vector<ColliderPost> posts;   // trunks
    std::vector<ColliderPost> bushes;  // soft (bushes.hpp), not bodies
    std::vector<FencePanel> panels;    // cut-out fence panels (not solid ones: those are boxes)
};

// The collider of one plant model at scale 1, if it has one (trees: the trunk; bushes).
bool plantPost(Model m, float& radius, float& height);
inline bool softPlant(Model m) { return m >= Model::BushA && m <= Model::AzaleaB; }  // bushes

// A building's boxes: the main body first, then a Victorian's porch (porchBoxes), placed.
struct Placement;
std::vector<ColliderBox> buildingBoxes(const Placement& p);

CellColliders cellColliders(const town::Plan& plan, grid::CellCoord cell);

}  // namespace gen
