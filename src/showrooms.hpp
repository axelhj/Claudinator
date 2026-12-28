#pragma once
#include "grid.hpp"

#include <glm/glm.hpp>
#include <cstdint>

namespace town {

enum class Showroom : std::uint8_t { None, Combined, Motorcycles, Performance, Classics };

struct ShowroomSite {
    glm::dvec2 plot, front;
    double setback;
    float base, footing, apron;
    Showroom kind;
    // The marker is on the approach. Map travel should land outside the glass.
    glm::dvec2 door() const { return plot+front*(setback-4.); }
    glm::dvec2 gate() const { return plot+front*(setback-1.); }
    grid::CellCoord cell() const { return grid::cellAt(plot.x,plot.y); }
};

}
