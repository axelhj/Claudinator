#pragma once

#include "roads.hpp"
#include "rng.hpp"
#include <cmath>

namespace town {

// Width can change at an intersection. Reuse its exact centre on both
// segments so routing, intersection paving and plot setbacks agree.
inline std::vector<Road> oldTownStreets(std::vector<Road> lines,Rng& r) {
    std::vector<Road> out;
    for (auto& line : lines) {
        const bool main=line.kind==RoadKind::Collector && r.chance(.62f);
        const double width=main ? r.uniform(6.7f,8.f) : r.uniform(4.05f,5.55f);
        if (r.chance(.5f)) std::reverse(line.pts.begin(),line.pts.end());
        for (std::size_t first=0;first+1<line.pts.size();) {
            const auto last=std::min(first+2+r.below(3),line.pts.size()-1);
            const double w=std::max(3.9,width-.46*double(first));
            Road road{line.kind,w,main ? 1.65 : 1.32,line.hood,false,{}};
            road.pts.assign(line.pts.begin()+first,line.pts.begin()+last+1);
            out.push_back(std::move(road));
            first=last;
        }
    }
    return out;
}

// Run a climbing high street diagonally across the fall line. Neighbourhood
// loops start and end on actual collector nodes, with narrower return lanes.
inline double climbingHeading(const terrain::Island& land, glm::dvec2 p, double fallback) {
    const auto rise = [&](glm::dvec2 d) { return land.height(p+d)-land.height(p-d); };
    const glm::dvec2 g(rise({72,0}),rise({0,72}));
    if (glm::length(g) < 5.) return fallback;
    const auto uphill = glm::normalize(g);
    const double pitch = std::min(.78, 8.6/glm::length(g));
    const auto axis = uphill*pitch + glm::dvec2(-uphill.y,uphill.x)*std::sqrt(1.-pitch*pitch);
    return std::atan2(axis.y,axis.x);
}

template<class Context, class Style, class Branch>
void terraceRoads(Context& c, const Style& st, Branch branch) {
    const auto spine = c.streets.front().pts;
    const auto& hood = c.hoods[std::size_t(c.hood)];
    const double phase = c.r.uniform(0.f,6.28f);
    for (double side : {-1.,1.}) {
        for (int first = c.r.range(1,4); first+7 < int(spine.size());) {
            const int last = std::min(int(spine.size())-1, first+c.r.range(10,17));
            const auto a = spine[first], b = spine[last], chord = b-a;
            first = last+c.r.range(3,5);
            if (glm::length(chord)<95.) continue;
            const auto normal = side * glm::normalize(glm::dvec2(-chord.y,chord.x));
            for (double depth : {hood.reach*c.r.uniform(.37f,.62f), 91., 62.}) {
                Road loop{RoadKind::Street,st.width*.84,st.sidewalk*.83,c.hood,false,{a}};
                const int steps = int((2.*depth + glm::length(chord))/15.);
                double height = c.island.height(a);
                for (int k = 1; k <= steps; ++k) {
                    const double t = double(k)/steps, ease = t*t*(3.-2.*t);
                    const double bow = 1.-std::pow(2.*t-1.,4.);
                    const auto p = k == steps ? b : a + ease*chord +
                        normal*depth*bow*(1.+.11*std::sin(7.*t+phase));
                    const double h = c.island.height(p);
                    if (!c.ok(p) || std::abs(h-height) > .114*glm::distance(p,loop.pts.back()) ||
                        c.island.reservesWater(p,15.)) break;
                    bool conflict = false;
                    for (const auto& road : c.streets) {
                        for (std::size_t n=1; n<road.pts.size(); ++n) {
                            const auto x=segmentCross(loop.pts.back(),p,road.pts[n-1],road.pts[n]);
                            if (x && x->x>1e-5 && x->x<1.-1e-5) conflict=true;
                            if (k>1 && k<steps-1 && segmentDistance(p,road.pts[n-1],road.pts[n])<18.) conflict=true;
                        }
                    }
                    if (conflict) break;
                    loop.pts.push_back(p);
                    height = h;
                }
                if (loop.pts.back() != b) continue;
                c.streets.push_back(std::move(loop));
                break;
            }
        }
    }
    const auto count = c.streets.size();
    if (count == 1) branch(c,0,0,st);
    else for (std::size_t i = 1; i < count; ++i) branch(c,i,1,st);
}

} // namespace town
