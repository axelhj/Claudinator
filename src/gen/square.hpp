// Neighbourhood squares (pure, thread-safe). Each residential and office neighbourhood that has
// room keeps a square (town::Plot::square, chosen with its streets: town::SquareSite) with a
// street on every side; the civic building (gen/civic.cpp) faces it from across the back street
// (town::Plot::civic). The square is paved, framed by rows of trees down both sides with
// benches between them facing in, and walkers loop through it from the sidewalk
// (crowd/sidewalks.cpp). Plot-local frame: x along `right`, y along `front` (the front street).
#pragma once

#include "grid.hpp"
#include "plan.hpp"
#include "mesh.hpp"
#include "scene.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace gen {

inline constexpr double kTreePitch = 7.0;  // m between the trees of a row

struct SquareLayout {
    double open = 0.0;              // y where the walks may start (near the back edge)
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

// A bench standing at b facing `dir` (unit xz): two cast-iron ends, a seat and a back (LOD 0-1;
// also Model::Bench, on sidewalks and in parks).
void bench(MeshBuilder& m, glm::vec3 b, glm::vec2 dir, int lod);
// The squares of the cell's plots: paving draped on the ground at sidewalk height (reaching
// out under the sidewalk), a stone edge, benches (LOD 0-1). Cell-local xz, absolute y.
void addSquares(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod);

}  // namespace gen
