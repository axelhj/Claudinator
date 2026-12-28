#pragma once
#include "gen/colliders.hpp"

namespace gen {

inline constexpr float kShowHalf=9.4f, kShowDepth=12.f, kShowHeight=4.2f;
inline constexpr float kPaneHalf=3.63f;
inline glm::vec3 paneCentre(const Placement& p,int pane) {
    return {pane ? 5.54f : -5.54f,kShowHeight*.5f,p.footprint.max.y-.07f};
}

Placement showroom(const town::ShowroomSite& site,const town::PlotRef& ref,glm::dvec2 origin);
std::vector<LocalBox> showroomBoxes(const Placement& p);
void drawShowroom(MeshBuilder& m,const Placement& p,int lod,const fire::Cell* damage);
void showroomRamp(MeshBuilder& m,const Placement& p);
void displayVehicles(std::vector<Plant>& cars,const Placement& p);
bool missingPane(const fire::Cell* damage,const Placement& p,int pane);

}
