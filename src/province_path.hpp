#pragma once

#include "plan.hpp"
#include "province.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <queue>

namespace town::province {

inline Point side(Point d) { return {-d.y,d.x}; }

// Keep the survey inside its own province. The identical route can
// then be built in any window containing it, independent of load order.
class Survey {
    const terrain::Island& land_;
    const Sketch& area_;
    const std::vector<Airfield>& fields_;
    Point min_,max_;
    double core_;
    static constexpr int size=48;
    static constexpr double step=span/size;

    bool clearOfSites(Point a,Point b,double margin) const {
        for (auto k:area_.airfields) {
            const auto& f=fields_[k];
            const auto u=f.local(a),v=f.local(b);
            const auto lo=glm::min(u,v),hi=glm::max(u,v);
            const double reach=f.length*.5+kPadEnd+margin;
            if (lo.x>reach || hi.x<-reach || lo.y>std::max(f.apronTo()+kPadBack,
                    f.widebodyAirport()?hub::halfLength:0.)+margin || hi.y<f.padFront()-margin) continue;
            const int n=std::max(1,int(std::ceil(glm::distance(a,b)/85.)));
            for (int i=0;i<=n;++i) if (f.covers(glm::mix(a,b,double(i)/n),margin)) return false;
        }
        for (const auto& t:area_.settlements) {
            if (t.town<0) continue;
            // The public street can finish just inside the exclusion
            // radius. Allow a route to leave that vertex, never to turn
            // back across the village or its market square.
            const bool terminal=a==t.anchor || b==t.anchor;
            const double clear=terminal ? std::min(core_+margin,glm::distance(t.centre,t.anchor)-.01)
                                        : core_+margin;
            if (segmentDistance(t.centre,a,b)<clear) return false;
        }
        return true;
    }

    Point vertex(int i) const {
        return min_+step*(Point(i%size,i/size)+.5);
    }
    int nearest(Point p) const {
        const auto q=glm::clamp(glm::ivec2((p-min_)/step),glm::ivec2(0),glm::ivec2(size-1));
        return q.y*size+q.x;
    }

    // Only coastal obstructions and reserved land require a detour.
    // Seed several neighbours directly, avoiding short dead spurs if a
    // runway occupies the closest survey vertex.
    std::vector<Point> detour(Point a,Point b,double margin) const {
        struct Item { double estimate; int at; };
        const auto order=[](Item a,Item b){
            return a.estimate>b.estimate || (a.estimate==b.estimate && a.at>b.at);
        };
        std::priority_queue<Item,std::vector<Item>,decltype(order)> open;
        std::array<double,size*size> cost{};
        std::array<int,size*size> parent{};
        std::array<bool,size*size> closed{};
        cost.fill(std::numeric_limits<double>::infinity());
        const auto connect=[&](Point p,int prior,int from,int radius) {
            for (int x=std::max(0,from%size-radius);x<=std::min(size-1,from%size+radius);++x)
                for (int z=std::max(0,from/size-radius);z<=std::min(size-1,from/size+radius);++z) {
                    const int to=z*size+x;
                    if (closed[to]) continue;
                    const auto q=vertex(to);
                    const double next=(prior<0 ? 0. : cost[prior])+glm::distance(p,q);
                    if (next>=cost[to] || !dry(p,q,margin,700.)) continue;
                    parent[to]=prior;
                    cost[to]=next;
                    open.push({next+glm::distance(q,b),to});
                }
        };
        connect(a,-1,nearest(a),1);
        while (!open.empty()) {
            int k=open.top().at;
            open.pop();
            if (closed[k]) continue;
            closed[k]=true;
            const auto p=vertex(k);
            if (glm::distance(p,b)<2.4*step && dry(p,b,margin,700.)) {
                std::vector<Point> via{b};
                for (;k>=0;k=parent[k]) via.push_back(vertex(k));
                via.push_back(a);
                std::reverse(via.begin(),via.end());
                std::vector<Point> result{a};
                for (std::size_t i=0;i+1<via.size();) {
                    auto j=via.size()-1;
                    while (j>i+1 && !dry(via[i],via[j],margin,650.)) --j;
                    result.push_back(via[j]);
                    i=j;
                }
                return result;
            }
            connect(p,k,k,1);
        }
        return {};
    }

public:
    Survey(const terrain::Island& land,const Sketch& area,const std::vector<Airfield>& fields,double core=175.)
        :land_(land),area_(area),fields_(fields),min_(centre(area.key)-span*.5),max_(min_+span),core_(core) {}

    double height(Point p) const { return land_.ground(p); }

    bool inside(Point p) const {
        return glm::all(glm::greaterThanEqual(p,min_)) && glm::all(glm::lessThanEqual(p,max_));
    }

    bool dry(Point a,Point b,double margin,double pitch) const {
        if (!inside(a) || !inside(b) || !clearOfSites(a,b,margin)) return false;
        const int n=std::max(1,int(std::ceil(glm::distance(a,b)/pitch)));
        for (int i=1;i<=n;++i) if (land_.shore(glm::mix(a,b,double(i)/n))<margin) return false;
        return true;
    }

    std::vector<Point> route(Point a,Point b,double margin) const {
        if (dry(a,b,margin,600.)) return {a,b};
        return detour(a,b,margin);
    }
};

}
