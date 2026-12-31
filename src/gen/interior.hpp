#pragma once

#include "gen/colliders.hpp"
#include "damage.hpp"
#include "gen/placement.hpp"

#include <optional>
#include <vector>

namespace gen {

enum class InteriorUse { House, Shop, Office, Tower, Civic, Industrial, Barn, Shed };

struct InteriorFloor {
    Footprint bounds;
    float base, top;
    FacadeSpec facade;
    int storey;
};

struct BrokenPane {
    int floor, face;
    Rect opening;
};
inline constexpr std::size_t kMaxBrokenPanes = 16;

struct IndustrialHall {
    Footprint bounds;
    float height;
    int officeFace;
    glm::vec3 opening;
    bool workshop;
};

struct ShopEntrance { glm::vec3 at,aperture; };

struct InteriorPlan {
    InteriorUse use;
    std::uint64_t seed;
    glm::dvec3 origin;
    glm::vec2 front;
    std::vector<InteriorFloor> floors;
    glm::vec3 door;
    glm::vec3 aperture;
    std::optional<Footprint> stairs, atrium;
    int atriumStoreys = 0;
    float roofParapet = 0;
    Crown crown = Crown::Flat;
    bool waterTank = false;
    std::vector<BrokenPane> broken{};
    std::optional<Footprint> shaft{};
    bool switchback=false, reverse=false, enclosed=false;
    std::optional<IndustrialHall> hall{};
    std::uint8_t partyWalls = 0;
    RowHouse rowHouse=RowHouse::None;
    bool apartments=false, residentialBlock=false;
    std::vector<ShopEntrance> shopDoors{};
    template<class Visit>
    void entrances(Visit visit) const {
        visit(door,aperture);
        for (const auto& d:shopDoors) visit(d.at,d.aperture);
    }
    Facility facility = Facility::None;
    town::Outline outline{};
    std::vector<fire::Breach> breaches{};
    bool breakWindow(glm::dvec3 hit);
    int floorAt(float localY) const;
    glm::vec3 liftAt(int floor) const;
    glm::vec3 local(glm::dvec3 world) const;
    glm::dvec3 world(glm::vec3 local) const;
};

inline bool hasInterior(const Placement& p) {
    return !p.fuel && !p.dealership() && p.type!=BuildingType::Barn &&
           p.type!=BuildingType::Shed && p.type!=BuildingType::Count;
}

std::optional<InteriorPlan> interiorPlan(const Placement& placement, glm::dvec2 cellOrigin);
std::optional<InteriorPlan> groundPlan(const Placement& placement,glm::dvec2 cellOrigin);

struct InteriorGeometry {
    std::vector<Vertex> mesh;
    CellColliders collision;
    glm::vec4 reception{};
};

enum class RoomUse { Hall, Living, Kitchen, Bedroom, Sales, Stock, Work, Lobby, Meeting, Chamber, Dispatch, Workshop, Storage, Bathroom };
struct InteriorRoom { RoomUse use; Footprint bounds; std::uint16_t unit=0; };
struct Apartment { Footprint bounds; glm::vec2 entry; int rooms; };
struct InteriorSeat { glm::vec3 at; glm::vec2 facing; bool officer=false; };
struct InteriorPart { glm::vec3 lo, hi; Surface surface; bool solid = true; };
struct InteriorLayout {
    std::vector<InteriorRoom> rooms;
    std::vector<Apartment> units{};
    std::vector<InteriorSeat> seats{};
    std::vector<InteriorPart> parts;
    std::vector<glm::vec3> trees;
    glm::vec4 reception{};
};

Footprint towerStair(const HighRiseParams& tower, const std::vector<HighRiseSection>& sections, bool& returning);
void planInteriorCore(InteriorPlan& plan);
InteriorLayout interiorLayout(const InteriorPlan& plan, int floor);
std::vector<InteriorPart> interiorStairs(const InteriorPlan& plan, int from);
InteriorGeometry interiorShell(const InteriorPlan& plan, int detail = 0);
CellColliders interiorCollision(const InteriorPlan& plan, int detail = 0);
inline constexpr std::uint32_t kIndoorSurface = 0x7FFFE130u;
inline constexpr float kInteriorWallDepth = .23f;

}                  
