#pragma once

#include <glm/glm.hpp>

#include <array>

namespace town::hub {

// Local axes follow the main runway and the terminal face. Keep the
// perpendicular runway clear of the terminal stands, gate and access road.
inline constexpr double crossU = -670., halfLength = 1600., halfWidth = 30.;
inline constexpr double left = -760., right = -422., front = -235.;
inline constexpr double taxiU = -494., taxiV = -163., lane = 17.;
inline constexpr std::array mainExits{-2103.,-1400.,0.,525.,910.,1470.,2103.};
inline constexpr std::array crossExits{-1501.,-970.,-510.,510.,970.,1501.};

struct Rect {
    double u0,u1,v0,v1;
    constexpr double area() const { return (u1-u0)*(v1-v0); }
    bool contains(glm::dvec2 q, double margin = 0.) const {
        return q.x>=u0-margin && q.x<=u1+margin && q.y>=v0-margin && q.y<=v1+margin;
    }
};

// The main runway owns both intersections. Subdivide the remaining
// surfaces so no two layers of asphalt or concrete occupy the same plane.
inline constexpr std::array runway{
    Rect{crossU-halfWidth,crossU+halfWidth,-halfLength,-30.},
    Rect{crossU-halfWidth,crossU+halfWidth,30.,halfLength}
};
inline constexpr Rect apron{500.,940.,65.,217.};
inline constexpr auto taxi = [] {
    std::array<Rect,8+mainExits.size()+crossExits.size()> r{};
    int n = 0;
    for (double u : mainExits) r[n++]={u-lane,u+lane,taxiV+lane,-30.};
    for (double v : crossExits) r[n++]={crossU+halfWidth,taxiU-lane,v-lane,v+lane};
    r[n++]={-2120.,crossU-halfWidth,taxiV-lane,taxiV+lane};
    r[n++]={crossU+halfWidth,2120.,taxiV-lane,taxiV+lane};
    r[n++]={taxiU-lane,taxiU+lane,-1518.,taxiV-lane};
    r[n++]={taxiU-lane,taxiU+lane,taxiV+lane,-30.};
    r[n++]={taxiU-lane,taxiU+lane,30.,1518.};
    r[n++]={320.,apron.u0,85.,119.};
    for (double u : {525.,910.}) r[n++]={u-lane,u+lane,30.,apron.v0};
    return r;
}();

inline bool paved(glm::dvec2 q, double margin) {
    if (apron.contains(q,margin)) return true;
    for (auto r : runway) if (r.contains(q,margin)) return true;
    for (auto r : taxi) if (r.contains(q,margin)) return true;
    return false;
}

}
