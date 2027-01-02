#pragma once

#include "terrain.hpp"
#include "vertex_pack.hpp"

namespace world {

inline bool rapidFlight(glm::dvec3 travel,double dt) {
    return dt>0. && glm::dot(travel,travel)>1000.*1000.*dt*dt;
}

inline bool distantAhead(glm::dvec2 offset,glm::dvec2 forward) {
    const double along=glm::dot(offset,forward);
    return along>=2048. && 4.*along*along>=glm::dot(offset,offset);
}

// Snap in blocks of eight samples. The four extra rows on each side
// keep the clip distance covered until the next block is needed.
struct FlightPreview {
    glm::dvec2 centre{};
    double pitch=0.;
    bool operator==(const FlightPreview&) const = default;

    static FlightPreview around(glm::dvec2 eye,double range) {
        double step=1024.;
        while (16.*step<range) step*=2.;
        return {glm::round(eye/(8.*step))*(8.*step),step};
    }

    pack::Mesh mesh(const terrain::Island& land,grid::Bounds bounds) const;
};
}
