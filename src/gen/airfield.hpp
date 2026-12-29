                                                                                               
                                                                                            
                                                                                              
                                                                                               
                                                                               
#pragma once

#include "gen/colliders.hpp"
#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <array>
#include <vector>

namespace gen {

inline constexpr float kApronLift = 0.025f;
// Match pbr_coverage.glsl. Both asphalt and concrete tarmac track the
// terrain underneath when a different streaming level takes over.
inline constexpr std::uint32_t kAirfieldPavement = 0x4150524eu;

                                                                                                     
struct Hangar {
    double u = 0.0, front = 0.0, back = 0.0;                                                         
    double half = 22.0;                                                
    double eave = 11.0, rise = 5.0;
    double doorHalf = 18.0, doorHeight = 8.5;
};
Hangar hangarOf(const town::Airfield& a);
inline int aircraftCount(const town::Airfield& a) {
    return town::largeAirport(a) ? std::clamp(int(std::lround(a.length/720.)),2,5) : 1;
}

inline glm::dvec2 aircraftStand(const town::Airfield& a, int index=0) {
    // Keep the hangar exit, jetways and the access road free. Face the
    // runway across a shared taxi lane with 14 m between neighbouring wings.
    if (index>0) return a.at(-44.+28.*(index-1),a.apronFrom()+52.);
    const auto h = hangarOf(a);
    return a.at(h.u,a.military ? h.front-25. : (h.front+h.back)*.5+1.);
}
// The widebodies face the runway on the west end of the apron. The
// opposing end has rotor clearance well away from the access road.
inline int widebodyCount(const town::Airfield& a) { return a.widebodyAirport() ? 2 : 0; }
inline glm::dvec2 widebodyStand(const town::Airfield& a, int index = 0) {
    return a.at(-230. + 85. * index, a.apronFrom() + 110.);
}
inline int heliCount(const town::Airfield& a) { return a.widebodyAirport() ? 2 : 0; }
inline glm::dvec2 heliStand(const town::Airfield& a, int index = 0) {
    return a.at(155. + 50. * index, a.apronFrom() + 80.);
}

inline constexpr double kAttackU = -94., kAttackV = 48.;
inline glm::dvec2 attackStand(const town::Airfield& a) { return a.at(kAttackU, a.apronFrom() + kAttackV); }
std::array<glm::dvec2, 2> barracksOf(const town::Airfield& a);

struct TerrainSurface;
void addFarAirfields(std::vector<Vertex>& out, const town::Plan& plan, glm::dvec2 origin, double size,
                     const TerrainSurface& terrain);
void addAirfields(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
                  const TerrainSurface* terrain = nullptr);
                                                                             
void airfieldFence(MeshBuilder& m,const town::Airfield& a,grid::CellCoord cell,int lod,
                   std::vector<FencePanel>* panels=nullptr);
void airfieldBoxes(std::vector<ColliderBox>& out, const town::Plan& plan, grid::CellCoord cell);

}                  
