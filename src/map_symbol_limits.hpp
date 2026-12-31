#pragma once

#include <glm/glm.hpp>

#include <cmath>
#include <vector>

namespace town::atlas {

// Reserve screen space in rank order. Distances are tested directly,
// avoiding jumps between buckets while the user is dragging the map.
class SymbolLayout {
    struct Spot { glm::dvec2 at; double radius; };
    glm::dvec2 size_;
    std::vector<Spot> used_;
    double gap_;
public:
    SymbolLayout(glm::dvec2 size,double mpp)
        : size_(size),gap_(3.+52.*glm::smoothstep(750.,6800.,mpp)) {}

    bool reserve(glm::dvec2 at,double radius) {
        if (at.x<0. || at.y<0. || at.x>=size_.x || at.y>=size_.y) return false;
        for (auto spot:used_) {
            const auto v=at-spot.at;
            const auto reach=gap_+radius+spot.radius;
            if (glm::dot(v,v)<reach*reach) return false;
        }
        used_.push_back({at,radius});
        return true;
    }

    static double radius(int population,double mpp) {
        if (population>=300000 && mpp<=9200.) return mpp>5000. ? 3.8 : 5.;
        if (population>=60000 && mpp<=3200.) return 4.;
        if (population>=20000 && mpp<=1600.) return 3.2;
        if (population>=3000 && mpp<=850.) return 2.8;
        if (population>=500 && mpp<=310.) return 2.2;
        if (mpp<=145.) return 1.8;
        return 0.;
    }
};

}
