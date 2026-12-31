#pragma once

#include "grid.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace town {

class Plan;
struct LayoutTile;

// Centre is the centre of the reserved parcel. The station occupies its
// left side, with a separate covered vehicle lane along the right wall.
struct Precinct {
    static constexpr float laneWidth=4.8f;
    static constexpr float padHeight=.035f;
    static constexpr float groundHeight=4.3f;
    static constexpr float storey=3.45f;
    static constexpr float padSide=5.8f;

    glm::dvec2 centre{},front{0,1};
    double base=0.;
    bool headquarters=false,underground=false;
    std::uint64_t seed=0;
    glm::vec2 half{}; // main building
    float footing=0;
    int floors() const { return headquarters ? 5 : 2; }
    float height() const { return groundHeight+(floors()-1)*storey; }
    grid::CellCoord cell() const { return grid::cellAt(centre.x,centre.y); }
    glm::dvec2 right() const { return {front.y,-front.x}; }
    glm::dvec3 at(double x,double y,double z) const {
        const auto p=centre+right()*x+front*z;
        return {p.x,base+y,p.y};
    }
    glm::dvec3 door() const { return at(-laneWidth*.5f,.03f,half.y); }
    glm::dvec3 garage() const { return at(half.x,.025f,half.y); }
    static glm::vec2 padOffset(int i,float depth) {
        return {i ? padSide : -padSide,depth-5.8f};
    }
    glm::dvec3 pad(int i) const {
        const auto p=padOffset(i,half.y);
        return at(p.x-laneWidth*.5f,height()+padHeight,p.y);
    }
};

// Includes the local district office, which is chosen when its tile streams in.
std::vector<Precinct> precinctsIn(const Plan& plan,grid::CellCoord cell);
std::vector<Precinct> precinctsIn(const Plan& plan,grid::CellCoord cell,const LayoutTile* tile);

}
