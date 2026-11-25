// Window library (pure, no GL). A WindowSpec describes one kind of window; addWindowModule
// builds one storey × one bay of wall with that window in it, in a wall Frame, so facades
// (facade.hpp) are grids of modules. Glass carries a windowId: pbr.frag / window.glsl hash it
// into per-window blinds, lit interiors and reflectivity.
#pragma once

#include "mesh.hpp"
#include "rng.hpp"

#include <cstdint>
#include <vector>

namespace gen {

enum class WindowKind : std::uint8_t {
    Punched,      // plain opening, one or two panes
    Sash,         // double-hung: two sashes, muntin grid per sash (3×2 = six-over-six)
    Casement,     // side-hung leaves with heavy mullions, optional transom
    Arched,       // round-headed, fanlight muntins, keystone
    Ribbon,       // horizontal band across the whole bay, aluminium mullions
    CurtainWall,  // floor-to-floor glass between fins, the wall is the spandrel
    Storefront,   // ground-floor shop glass with a door, kickplate and transom
    RollUp,       // corrugated roll-up door with a housing above
    Dormer,       // small gabled box with a window, set on a roof (addDormer)
    Bay,          // canted three-sided bay projecting from the wall (addBay)
    Count
};
inline constexpr int kWindowKinds = static_cast<int>(WindowKind::Count);
const char* windowKindName(WindowKind k);

// Glass class: how window.glsl dresses the glass (blinds, lights, coating).
enum class Glass : std::uint8_t { Home, Office, Shop, Curtain };

struct WindowSpec {
    WindowKind kind = WindowKind::Punched;
    float width = 1.2f, height = 1.6f;  // opening; arched openings measure to the crown
    float sill = 0.9f;                  // opening bottom above the storey floor
    float depth = 0.12f;                // reveal: wall face back to the frame
    float frame = 0.06f;                // frame bar width
    int cols = 1, rows = 1;             // panes; for Sash per sash
    bool arch = false;                  // round head (always on for Arched)
    bool shutters = false, lintel = false, sillTrim = false;
    bool door = false;  // a painted door leaf (glass lite above); Storefront: a glass door
    Surface frameSurface{Material::TrimPaint, {0.92f, 0.92f, 0.9f}};
    Surface trimSurface{Material::TrimPaint, {0.92f, 0.92f, 0.9f}};  // sill, lintel, keystone
    glm::vec3 shutterTint{0.12f, 0.22f, 0.16f};
    glm::vec3 glassTint{1.0f};
    Glass glass = Glass::Home;
};

// Typical proportions and trim for a kind, then seeded variation of the same.
WindowSpec defaultWindow(WindowKind k);
WindowSpec randomWindow(Rng& r, WindowKind k);
// A front door: a punched opening from the floor with a painted leaf and a glass lite.
WindowSpec defaultDoor();

// windowId bit layout (shared with shaders/window.glsl):
//   bit 31 = 0: a real window. Bits 28..29 = Glass class, bit 30 = kWindowStrip (a glass strip
//   whose uv.x counts panes; the shader paints mullions and spans rooms over several panes),
//   bits 0..27 = per-window seed (≠ 0).
//   bit 31 = 1: a LOD2 painted facade (see facade.hpp).
inline constexpr std::uint32_t kWindowStrip = 0x40000000u;
std::uint32_t windowId(std::uint64_t seed, Glass g);

// The opening for `spec` inside one module `cell` (wall-frame rect: one bay × one storey):
// centred, bottom at cell.min.y + sill. Ribbon, CurtainWall and Storefront stretch across.
Rect openingIn(Rect cell, const WindowSpec& spec);

// One module. LOD0: wall (`wall` surface) round the opening, reveal, frame, glass, muntins and
// trim; LOD1: just the glass as a flat quad 2 cm proud of the wall plane (the caller draws the
// wall). Dormer / Bay specs build a plain punched module here; use addDormer / addBay.
void addWindowModule(MeshBuilder& m, const Frame& f, Rect cell, const WindowSpec& spec,
                     const Surface& wall, std::uint32_t id, int lod);

// A canted bay over the whole module: three faces with windows of `spec`, flat roof with a
// cornice, a soffit when it doesn't start on the ground. Behind it the plain wall.
void addBay(MeshBuilder& m, const Frame& f, Rect cell, const WindowSpec& spec,
            const Surface& wall, const Surface& roof, std::uint32_t id, int lod);

// A gabled dormer whose front sits in the vertical plane of `f` (z = 0) at x = centre,
// standing on height `base`, running `back` metres into the roof behind it.
void addDormer(MeshBuilder& m, const Frame& f, float centre, float base, float back,
               const WindowSpec& spec, const Surface& wall, const Surface& roof,
               std::uint32_t id, int lod);

// Every kind on a 2-storey showcase wall (centred on x = 0, facing +z at z = zWall).
void buildWindowShowcase(std::vector<Vertex>& out, float zWall);

}  // namespace gen
