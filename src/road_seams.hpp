#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace town::seams {

// Sixteen 2048 m layout tiles make a district. Both sides use exactly the
// same port, even when surveying the road in the opposite direction.
inline constexpr double span=32768.;
using Point=glm::dvec2;

inline void connect(std::vector<Point>& points) {
    std::vector<Point> result,ports;
    for (std::size_t k=1;k<points.size();++k) {
        const auto a=points[k-1],b=points[k];
        ports.clear();
        for (int axis:{0,1}) {
            const bool forward=a[axis]<b[axis];
            const auto lo=forward ? a : b,hi=forward ? b : a;
            for (double edge=(std::floor(lo[axis]/span)+1.)*span;edge<hi[axis];edge+=span) {
                auto p=lo+(hi-lo)*((edge-lo[axis])/(hi[axis]-lo[axis]));
                p[axis]=edge;
                // Do not create a sliver at a bend or a grid corner.
                if (glm::distance(p,lo)>.1 && glm::distance(p,hi)>.1) ports.push_back(p);
            }
        }
        if (!ports.empty()) {
            if (result.empty()) result.assign(points.begin(),points.begin()+std::ptrdiff_t(k));
            std::sort(ports.begin(),ports.end(),[&](Point p,Point q) {
                return glm::dot(p-q,b-a)<0.;
            });
            for (auto p:ports) if (glm::distance(result.back(),p)>.1) result.push_back(p);
        }
        if (!result.empty()) result.push_back(b);
    }
    if (!result.empty()) points.swap(result);
}
}
