#pragma once

#include "rng.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace town::blocks {

inline bool freeCorners(std::uint64_t seed) {
    return Rng(rng::hash(seed,0xF35D)).chance(.15f);
}

// Draw points in the disc without assigning them sectors. Sorting the
// points around their centroid yields a cycle. Reject re-entrant or
// sharp corners and leave room for both rings of streets and the shops.
inline bool scatteredCourt(std::array<glm::dvec2,5>& points,int n,Rng& rng) {
    using Point=glm::dvec2;
    for (int attempt=0;attempt<96;++attempt) {
        Point mean{};
        int used=0;
        for (int draw=0;used<n && draw<48;++draw) {
            const Point p{rng.uniform(-1.f,1.f),rng.uniform(-1.f,1.f)};
            if (glm::dot(p,p)>1. || glm::dot(p,p)<.185) continue;
            bool separate=true;
            for (int j=0;j<used;++j)
                if (glm::dot(points[j]-p,points[j]-p)<.49) separate=false;
            if (!separate) continue;
            points[used++]=p;
            mean+=p;
        }
        if (used<n) continue;
        mean/=double(n);
        double radius=0.;
        for (int i=0;i<n;++i) {
            points[i]-=mean;
            radius=std::max(radius,glm::length(points[i]));
        }
        if (radius<.3) continue;
        for (int i=0;i<n;++i) points[i]/=radius;
        const auto angle=[](Point p) {return std::atan2(p.y,p.x);};
        std::sort(points.begin(),points.begin()+n,[&](Point a,Point b){return angle(a)<angle(b);});
        bool clear=true;
        for (int i=0;i<n && clear;++i) {
            const Point p=points[i],a=points[(i+1)%n]-p,b=points[(i+n-1)%n]-p;
            if (glm::length(a)<.70 || glm::length(b)<.70 || a.x*b.y-a.y*b.x<=0.) {clear=false;break;}
            const double cosine=glm::dot(glm::normalize(a),glm::normalize(b));
            const double along=-glm::dot(a,p)/glm::dot(a,a);
            clear=cosine<.735 && cosine>-.608 && along>.25 && along<.75 &&
                  glm::length(p+along*a)>(n==3 ? .425 : .51);
        }
        if (clear) return true;
    }
    return false;
}

}
