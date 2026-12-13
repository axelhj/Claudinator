#pragma once

#include "grid.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <cmath>

namespace terrain {

                                                                         
                                                                              
inline float projectedErrorOfCell(const Island& land, grid::CellCoord cell) {
    const auto origin = grid::cellOrigin(cell);
    double error = 0.0;
    for (double z : {48.0, 128.0, 208.0})
        for (double x : {48.0, 128.0, 208.0}) {
            const auto p = origin + glm::dvec2(x, z);
            const double h = land.ground(p);
            for (const glm::dvec2 step : {glm::dvec2(16.0, 0), {0, 16.0}}) {
                const double a = land.ground(p - step), b = land.ground(p + step);
                const double bend = std::abs(0.5 * (a + b) - h);
                const double grade = std::abs(b - a) / 32.0;
                error = std::max(error, bend + 0.18 * grade);
            }
        }
    return float(error);
}

}                      
