#include "terrain.hpp"

#include <algorithm>
#include <limits>

namespace terrain {

void Island::placeMassif() {
    if (massif_.placed) return;
    Rng random(rng::hash(seed_, 0x138));
    const auto inland = -beachDir_;
    const glm::dvec2 across(-inland.y, inland.x);
    double best = std::numeric_limits<double>::infinity();
    Massif chosen;
    for (int i = 0; i < 32; ++i) {
        const double depth = random.uniform(-0.15f, 0.40f);
        const double offset = random.uniform(-0.55f, 0.55f);
        const auto summit = mainCentre_ + mainlandRadius_ * (depth * inland + offset * across);
        const double reach = Massif::kReach;
        if (mainShore(summit) < reach + 1000.0 || glm::length(summit) < 19000.0) continue;
        for (const auto direction : {inland, -inland, across, -across}) {
            const auto valley = summit + reach * direction;
            if (mainShore(valley) < 1800.0) continue;
            const double floor = height(valley);
            const double base = height(summit);
            if (floor < 8.0 || floor > 240.0 || base > 400.0) continue;
            const double grade = std::abs(height(valley - 200.0 * direction) - floor) / 200.0;
            if (grade > 0.2) continue;
            const double score = floor + 0.35 * base + 300.0 * grade;
            if (score >= best) continue;
            best = score;
            chosen = {summit, valley, direction, true};
        }
    }
    massif_ = chosen;
}

}                      
