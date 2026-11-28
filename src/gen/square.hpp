// Neighbourhood squares (pure, thread-safe). Each residential and office neighbourhood keeps
// one plot on its collector near the centre as a square (town::Plot::square): the back part is
// the civic building's lot (gen/civic.cpp), the rest is paved, framed by rows of trees down both
// sides with benches between them facing in, and walkers loop through it from the sidewalk
// (crowd/sidewalks.cpp). Plot-local frame: x along `right`, y along `front` (the street side).
#pragma once

#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace gen {

inline constexpr double kCivicDepth = 30.0;  // m of the square's back taken by the civic lot
inline constexpr double kTreePitch = 7.0;    // m between the trees of a row

struct SquareLayout {
    glm::dvec2 civicMin, civicMax;  // the civic building's lot
    double open = 0.0;              // y where the open paving starts (in front of the lot)
    double rowX = 0.0;              // tree rows at x = ±rowX
    std::vector<double> treeY;      // along each row
    struct Bench {
        glm::dvec2 at;  // plot-local
        double facing;  // +1 faces +x, -1 faces -x
    };
    std::vector<Bench> benches;
    // Two walking loops from the front edge's middle (y = h.y) through the square and back:
    // left (x < 0) and right, plot-local.
    std::vector<glm::dvec2> loops[2];
};
SquareLayout squareLayout(const town::Plot& plot);
// Plot-local to world.
inline glm::dvec2 onPlot(const town::Plot& plot, glm::dvec2 q) { return plot.centre + plot.right() * q.x + plot.front * q.y; }

// The squares of the cell's plots: paving draped on the ground at sidewalk height (reaching
// out under the sidewalk), a stone edge, benches (LOD 0-1). Cell-local xz, absolute y.
void addSquares(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod);

}  // namespace gen
