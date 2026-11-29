// Building generators (pure, no GL). Each type has Params with `randomize(Rng&, lot)` and
// `generate(MeshBuilder&, const Params&, lod)`; generateBuilding dispatches on the type.
// Buildings stand on y = 0 inside their lot (cell-local xz) and face `front` (an index into
// footprintWalls: 0 = +z, 1 = +x, 2 = -z, 3 = -x).
#pragma once

#include "gen/facade.hpp"
#include "mesh.hpp"
#include "rng.hpp"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace gen {

enum class BuildingType : std::uint8_t { Office, HighRise, Victorian, Barn, Warehouse, Shed, Civic, Loft, Villa, Flex, Count };
inline constexpr int kBuildingTypes = static_cast<int>(BuildingType::Count);
const char* buildingTypeName(BuildingType t);
std::optional<BuildingType> parseBuildingType(std::string_view name);

struct Footprint {
    glm::vec2 min{0.0f}, max{0.0f};
    glm::vec2 size() const { return max - min; }
    glm::vec2 centre() const { return (min + max) * 0.5f; }
    Footprint inset(float d) const { return {min + d, max - d}; }
};

// ---- Office: 2-5 floors; curtain wall, ribbon windows over spandrels or punched precast;
// parapet, rooftop plant (HVAC), stair penthouse, entrance canopy. Loft (its own type, low
// downtown patches): an old brick loft or office, 3-5 floors of big arched or casement
// windows over shopfronts, a cornice, often a wooden water tank on the roof. ----------------
enum class OfficeStyle : std::uint8_t { Curtain, Ribbon, Punched, Loft };
struct OfficeParams {
    Footprint box;  // the building's footprint
    int front = 0;
    OfficeStyle style = OfficeStyle::Ribbon;
    FacadeSpec facade;
    float parapet = 1.0f;  // height above the roof
    int hvac = 2;          // rooftop units
    bool canopy = true;
    bool waterTank = false;  // Loft
    bool shops = false;      // shop fronts on the street wall (shopfront.hpp): most lofts, some offices
    std::uint64_t seed = 0;
};
OfficeParams randomOffice(Rng& r, Footprint lot, int front, std::uint64_t seed);
OfficeParams randomLoft(Rng& r, Footprint lot, int front, std::uint64_t seed);
// Rebuilds the facade from the style and the other fields (after editing them).
void styleOffice(Rng& r, OfficeParams& p);
void generateOffice(MeshBuilder& m, const OfficeParams& p, int lod);

// ---- High-rise: 20-45 floors; optional podium, 1-3 setback tiers of curtain wall, ribbon or
// punched grid, and a crown that shapes the skyline at every LOD. ---------------------------
enum class Crown : std::uint8_t { Flat, Spire, Pyramid, Stepped, Mast };
struct HighRiseParams {
    Footprint box;  // podium (or tower base) footprint
    int front = 0;
    bool podium = true;
    FacadeSpec podiumFacade;
    float towerInset = 3.0f;  // tower inside the podium edge
    int floors = 30;          // tower storeys above the podium
    int tiers = 2;            // setbacks
    float setback = 2.0f;     // inset per tier
    FacadeSpec tower;         // floors / seed are set per tier
    Crown crown = Crown::Flat;
    float crownHeight = 12.0f;
    std::uint64_t seed = 0;
};
HighRiseParams randomHighRise(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateHighRise(MeshBuilder& m, const HighRiseParams& p, int lod);

// ---- Victorian: 1-3 storeys, 2-3 (rarely 4) tall sash windows across, bay windows on the front, porch, steep
// gabled or hipped shingle roof with dormers or an attic window, optional corner turret,
// pastel siding with contrasting trim (or brick). -----------------------------------------
enum class VictorianRoof : std::uint8_t { SideGable, FrontGable, Hip };
struct VictorianParams {
    Footprint box;
    int front = 0;
    FacadeSpec facade;  // the front (bay window + door); the other walls drop the bay
    VictorianRoof roof = VictorianRoof::FrontGable;
    float pitch = 1.0f;  // rise / half span
    Surface roofSurface{Material::Shingles};
    int dormers = 0;     // on the front slope (side gable / hip)
    bool turret = false;
    int turretCorner = 0;  // 0 = front-left, 1 = front-right
    bool porch = true;
    float porchDepth = 2.2f;
    std::uint64_t seed = 0;
};
VictorianParams randomVictorian(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateVictorian(MeshBuilder& m, const VictorianParams& p, int lod);
// An axis-aligned box in the building's own space (y up from the pad).
struct LocalBox {
    glm::vec3 min{0.0f}, max{0.0f};
};
// The porch's solid parts, for colliders: the deck first, then the steps (top riser first),
// the posts and the rails (balusters and all). None without a porch.
std::vector<LocalBox> porchBoxes(const VictorianParams& p);
// The ground it covers: the box, the porch in front of it and the turret round its corner.
Footprint victorianFootprint(const VictorianParams& p);

// ---- Barn-house: a tall single-volume shell, gable end to the street with big sliding doors
// and a loft door, gambrel or gable roof, sparse small windows, optional cupola. -----------
struct BarnParams {
    Footprint box;
    int front = 0;
    float eave = 5.0f;    // wall height
    bool gambrel = true;  // else a plain gable
    float pitch = 1.0f;   // gable: rise / half span
    Surface wall{Material::Clapboard, {0.62f, 0.2f, 0.16f}}, trim{Material::TrimPaint};
    Surface roof{Material::StandingSeam, {0.45f, 0.62f, 0.52f}};
    int sideWindows = 3;  // per long wall
    bool cupola = false;
    std::uint64_t seed = 0;
};
BarnParams randomBarn(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateBarn(MeshBuilder& m, const BarnParams& p, int lod);

// ---- Warehouse: corrugated steel hall on a concrete plinth, dock-high roll-up doors with
// bumpers and a canopy on the front, a 2-storey office annex with a ribbon window band at one
// end, skylights on the flat roof. ------------------------------------------------------
struct WarehouseParams {
    Footprint hall, annex;  // annex sits at one front corner (empty size = none)
    int front = 0;
    float height = 8.0f;  // hall wall height
    int docks = 3;
    Surface cladding{Material::CorrugatedSteel};
    FacadeSpec annexFacade;
    bool skylights = true;
    std::uint64_t seed = 0;
};
WarehouseParams randomWarehouse(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateWarehouse(MeshBuilder& m, const WarehouseParams& p, int lod);

// ---- Shed: a garden shed, a garage or a carport, at a back corner of its lot (shed.cpp). ----
struct ShedParams {
    Footprint box;
    int front = 0;
    float eave = 2.2f, rise = 0.8f;  // rise: per metre of half span
    bool garage = false;             // a wide roll-up door
    bool carport = false;            // (a garage) open: posts under a flat roof
    Surface wall{Material::Clapboard}, roof{Material::Shingles};
    std::uint64_t seed = 0;
};
ShedParams randomShed(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateShed(MeshBuilder& m, const ShedParams& p, int lod);
struct LocalBox;
std::vector<LocalBox> carportBoxes(const ShedParams& p);  // posts, then the roof

// ---- Civic: a court or town hall (civic.cpp). A symmetric block on a plinth, a columned
// portico with a pediment (a clock) over steps, a hipped roof with a cupola, a flagpole. ----
struct CivicParams {
    Footprint box;  // the block (the portico and steps stand in front of it)
    int front = 0;
    FacadeSpec facade;
    int columns = 4;  // 4 or 6
    float spacing = 2.9f, porticoDepth = 3.6f, plinth = 1.2f;
    Surface stone{Material::Concrete}, trim{Material::TrimPaint}, roof{Material::StandingSeam};
    Surface dome{Material::StandingSeam};
    bool cupola = true, clock = true;
    glm::vec3 flag{0.1f, 0.2f, 0.6f};
    int poleSide = 1;  // the flagpole right (+1) or left (-1) of the steps, seen from the front
    std::uint64_t seed = 0;
};
CivicParams randomCivic(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateCivic(MeshBuilder& m, const CivicParams& p, int lod);
// The ground it takes: block, portico and steps.
Footprint civicFootprint(const CivicParams& p);
// Solid parts for colliders besides the block: plinth, portico deck, steps (top first),
// columns, entablature and pediment, flagpole.
std::vector<LocalBox> civicBoxes(const CivicParams& p);

// ---- Villa: an American suburban house (villa.cpp), 1-2 floors, low and wide, a low hipped
// or side-gabled roof, plain windows, low-saturation pastel siding, often an attached garage
// set back a little at one side, a chimney now and then. --------------------------------
struct VillaParams {
    Footprint box;  // the house (the garage stands beside it)
    int front = 0;
    FacadeSpec facade;
    bool hip = true;
    float pitch = 0.4f;  // rise / half span
    Surface roof{Material::Shingles};
    float garageWidth = 0.0f, garageDepth = 6.5f, garageSet = 0.8f;  // width 0 = none
    int garageSide = 1;  // +1 right of the house seen from the street, -1 left
    bool chimney = false;
    std::uint64_t seed = 0;
};
VillaParams randomVilla(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateVilla(MeshBuilder& m, const VillaParams& p, int lod);
Footprint villaFootprint(const VillaParams& p);  // house and garage
std::vector<LocalBox> villaBoxes(const VillaParams& p);  // the garage (none without one)

// ---- Flex: a low office front with a workshop hall behind (flex.cpp), one or two per
// neighbourhood, by its square or on the outskirts. --------------------------------------
struct FlexParams {
    Footprint box;  // office and hall
    int front = 0;
    FacadeSpec office;
    float officeDepth = 8.0f, hallHeight = 8.0f;
    Surface cladding{Material::CorrugatedSteel};
    int doors = 1;     // roll-up doors in the hall's side wall
    int doorSide = 1;  // +1 right seen from the street, -1 left
    std::uint64_t seed = 0;
};
FlexParams randomFlex(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateFlex(MeshBuilder& m, const FlexParams& p, int lod);

// Params of any type (only the one matching `type` is used), so they can be edited and rebuilt.
struct BuildingParams {
    BuildingType type = BuildingType::Office;
    OfficeParams office;
    HighRiseParams highRise;
    VictorianParams victorian;
    BarnParams barn;
    WarehouseParams warehouse;
    ShedParams shed;
    CivicParams civic;  // Loft uses `office`
    VillaParams villa;
    FlexParams flex;
};
BuildingParams randomBuilding(BuildingType type, std::uint64_t seed, Footprint lot, int front);
void generateBuilding(MeshBuilder& m, const BuildingParams& p, int lod);
// The ground the building stands on (its box, plus porch / annex).
Footprint footprintOf(const BuildingParams& p);
// Dispatch: seeded params for `type` on `lot`, then its mesh.
void generateBuilding(MeshBuilder& m, BuildingType type, std::uint64_t seed, Footprint lot,
                      int front, int lod);

// The showcase lot on the plaza's west side (`building` views), front facing +z.
inline const Footprint kShowcaseLot{{-60.0f, -12.0f}, {-36.0f, 12.0f}};

// ---- Shared parts ----------------------------------------------------------------------
// A building built facing +z round the origin (x along its front): canonical (x, z) turned to
// `front` (0 = +z, 1 = +x, 2 = -z, 3 = -x); placeFrom turns vertices [first, end) and moves
// them onto `centre`.
glm::vec3 turnFront(glm::vec3 v, int front);
void placeFrom(MeshBuilder& m, std::size_t first, glm::vec2 centre, int front);
// A box `width` along the front wall and `depth` deep, centred along the front, its front wall
// `setback` behind the lot's front edge.
Footprint frontBox(Footprint lot, int front, float width, float depth, float setback);
// Facade on all four walls; wall i gets face index (i - front) mod 4, so face 0 is the front.
void facadeAround(MeshBuilder& m, const Footprint& f, const FacadeSpec& s, int front, int lod,
                  float y = 0.0f);
// A plain wall `height` tall with window modules in a few non-overlapping cells (sorted by x;
// each inside [0, width] × [0, height]): LOD0 fills the wall round the cells, LOD1+ draws the
// whole wall and flat glass.
struct Opening {
    Rect cell;
    WindowSpec spec;
    std::uint32_t id = 0;
};
void wallWithOpenings(MeshBuilder& m, const Wall& w, float height,
                      const std::vector<Opening>& openings, const Surface& wall, int lod);
// Flat roof at y with a parapet of the given height (LOD2: just the outer band and a lid).
void flatRoof(MeshBuilder& m, const Footprint& f, float y, float parapet, const Surface& wall,
              int lod);
// A rooftop plant unit: casing + fan (LOD0) on the roof at y.
void hvacUnit(MeshBuilder& m, glm::vec2 centre, glm::vec2 half, float y, int lod);

}  // namespace gen
