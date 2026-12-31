#pragma once

#include "gen/parcel_geometry.hpp"
#include "gen/parcel_ground.hpp"

namespace gen::parcel {

struct Bend {
    struct Section {
        glm::vec2 north,south;
        glm::vec2 centre() const { return (north+south)*.5f; }
        glm::vec2 normal() const { return glm::normalize(north-south); }
        float width() const { return glm::length(north-south); }
    };

    std::array<Section,5> rows;
    Bend(const Placement& front,const Placement& back) {
        const auto a=front.outline.ring(front.footprint.min,front.footprint.max);
        const auto b=back.outline.ring(back.footprint.min,back.footprint.max);
        for (int i=0;i<5;++i) rows[i]={a[2+i],-b[6-i]};
    }

    template<class Edge>
    float sample(float x,const Edge& edge) const {
        for (int i=0;i<4;++i) {
            const auto a=edge(i),b=edge(i+1);
            if (x>=b.x) return glm::mix(a.y,b.y,std::clamp((x-a.x)/(b.x-a.x),0.f,1.f));
        }
        return edge(4).y;
    }
    float wall(float x,bool north) const {
        return sample(x,[&](int i) { return north ? rows[i].north : rows[i].south; });
    }
    float middle(float x) const {
        return sample(x,[&](int i){ return rows[i].centre(); });
    }
};

}
