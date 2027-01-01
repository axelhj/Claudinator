#pragma once

#include "grid.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cassert>

namespace terrain {

                                                                         
                                                                              
// Reuse a sparse elevation grid to measure curvature. A tilted plane
// needs no more triangles than level ground, even high on a mountain.
// Test the diagonal too, so a saddle is not mistaken for a flat patch.
struct ReliefSurvey {
    static constexpr int maxSteps=8;
    double low=1e9,high=-1e9,bend=0.;
    ReliefSurvey(const Island& land,glm::dvec2 origin,double size,int steps) {
        assert(steps>0 && steps<=maxSteps);
        const double step=size/steps;
        double grid[maxSteps+1][maxSteps+1];
        for (int j=0;j<=steps;++j) for (int i=0;i<=steps;++i) {
            const double h=land.ground(origin+glm::dvec2(i,j)*step);
            grid[j][i]=h;
            low=std::min(low,h);
            high=std::max(high,h);
            const auto measure=[&](double back,double mid) {
                bend=std::max(bend,std::abs(.5*(back+h)-mid));
            };
            if (i>=2) measure(grid[j][i-2],grid[j][i-1]);
            if (j>=2) measure(grid[j-2][i],grid[j-1][i]);
            if (i>=2 && j>=2) measure(grid[j-2][i-2],grid[j-1][i-1]);
        }
    }
};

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
