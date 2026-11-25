// Facade layout (pure, no GL): one wall as storeys × bays of window modules (windows.hpp).
// Bays come from a seeded rhythm of two window types (e.g. A B A A B A), optionally mirrored;
// the ground floor can have its own type (shops, a door) and the top floor too (attic); solid
// corner strips frame the bays; every n-th upper floor may swap A and B.
//   Curtain walls and ribbons on the upper floors are strips: one glass quad per storey whose
//   uv.x counts panes (window.glsl gives each pane its own look), fins per bay line.
//   LOD0: full modules.  LOD1: one flat wall quad per region + flat glass quads.
//   LOD2: flat wall quads whose windowId (bit 31) tells window.glsl to paint the same grid.
#pragma once

#include "gen/windows.hpp"
#include "mesh.hpp"
#include "rng.hpp"

#include <cstdint>
#include <string>

namespace gen {

struct FacadeSpec {
    int floors = 3;  // storeys, ground floor included
    float groundHeight = 3.8f, floorHeight = 3.3f;
    float bay = 3.0f;     // target bay width; each wall fits a whole number of bays
    float corner = 0.0f;  // solid strip at each end of every wall
    WindowSpec a, b;
    std::uint32_t rhythm = 0;  // bit i set: bay i (mod rhythmLength) uses b
    int rhythmLength = 1;
    bool symmetric = true;  // bay i and bay n-1-i match
    int swapEvery = 0;      // every n-th upper floor swaps a and b (0 = never)
    bool groundOwn = false;  // the ground floor uses `ground` instead of the rhythm
    WindowSpec ground;
    bool door = false;  // a door in the middle ground-floor bay of the front wall
    WindowSpec doorSpec = defaultDoor();
    bool topOwn = false;  // the top floor (if above the ground) uses `top`
    WindowSpec top;
    int detailFloors = 1000;  // LOD0: floors from this one up get flat (LOD1) windows
    Surface wall{Material::Brick}, groundWall{Material::Brick};
    std::uint64_t seed = 0;  // window ids
};

float facadeHeight(const FacadeSpec& s);
// A seeded rhythm of 1..5 bays with at least one A, e.g. "ABA".
void randomRhythm(Rng& r, FacadeSpec& s);
std::string rhythmString(const FacadeSpec& s);
// The window used at (floor, bay) of a wall with `bays` bays; `front` walls get the door.
const WindowSpec& windowAt(const FacadeSpec& s, int floor, int bay, int bays, bool front);

// Builds one wall from y = 0 (frame origin) to facadeHeight. `face` (0..3) varies window ids
// between walls; face 0 is the front.
void buildFacade(MeshBuilder& m, const Wall& wall, const FacadeSpec& s, int face, int lod);

// LOD2 painted-window id for a region whose module is bay × floorHeight (layout in the .cpp,
// decoded by paintedWindow() in shaders/window.glsl).
std::uint32_t paintedFacadeId(float bay, float floorHeight, const WindowSpec& w, unsigned variant);

// Three copies of one facade box (LOD 0, 1, 2) east of the plaza, walls facing -x.
void buildFacadeShowcase(std::vector<Vertex>& out);

}  // namespace gen
