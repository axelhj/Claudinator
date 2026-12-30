#include "terrain_cut.hpp"

#include <algorithm>
#include <cmath>

namespace terrain {

void Cut::buildIndex() {
    index.clear();
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const std::size_t next = (i + 1) % pts.size();
        if (!std::isfinite(floor[i]) || !std::isfinite(floor[next]) || pts[i] == pts[next]) continue;
        const glm::dvec2 a = pts[i], b = pts[next];
        const glm::dvec2 lo = glm::min(a, b) - kReach, hi = glm::max(a, b) + kReach;
        const grid::CellCoord c0 = grid::cellAt(lo.x, lo.y), c1 = grid::cellAt(hi.x, hi.y);
        for (int z = c0.z; z <= c1.z; ++z)
            for (int x = c0.x; x <= c1.x; ++x) index[grid::key({x, z})].push_back(std::uint32_t(i));
    }
}

double Cut::apply(glm::dvec2 p, double h) const {
    if (deferred) return deferred(p, h);
    const auto it = index.find(grid::key(grid::cellAt(p.x, p.y)));
    if (it == index.end()) return h;
    for (const std::uint32_t i : it->second) {
        const std::size_t j = (i + 1) % pts.size();
        const glm::dvec2 a = pts[i], d = pts[j] - a;
        const double t = std::clamp(glm::dot(p - a, d) / glm::dot(d, d), 0.0, 1.0);
        const double dist = glm::length(a + d * t - p);
        if (dist > kReach) continue;
        if (std::isnan(floor[i]) || std::isnan(floor[j])) continue;
        const double f = glm::mix(double(floor[i]), double(floor[j]), t);
        const double width = widths.empty() ? half : glm::mix(double(widths[i]), double(widths[j]), t);
        double run=std::max(0.,dist-width),rise=0.;
        if (!approaches.empty()) {
            // A road crossing the line must ride out of the cutting.
            // Taper the approach along the line as well as across it.
            const double ramp=std::min(run,glm::mix(double(approaches[i]),double(approaches[j]),t));
            rise=ramp/8.;
            run-=ramp;
        }
        h=std::min(h,f+rise+run/batter);
    }
    return h;
}

}                      
