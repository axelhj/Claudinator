#pragma once

#include "airfield_clearance.hpp"
#include "plan.hpp"
#include "province.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <queue>

namespace town::province {

inline Point side(Point d) { return {-d.y,d.x}; }

class Survey {
    const terrain::Island& land_;
    const Sketch& area_;
    const std::vector<Airfield>& fields_;
    Point min_,max_;
    double core_;
    static constexpr int size=48;
    static constexpr double step=span/size;

    bool clearOfSites(Point a,Point b,double margin) const {
        for (auto k:area_.airfields)
            if (crossesAirfield(fields_[k],a,b,margin)) return false;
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

    // Rank mountain corridors before generating their smaller bends.
    // Carry a grade envelope across the whole chord so one long climb
    // cannot masquerade as a sequence of easy individual steps.
    double costOverLand(Point a,Point b,double limit) const {
        const double length=glm::distance(a,b);
        if (!limit || !length) return length;
        const int steps=std::max(1,int(std::ceil(length/540.)));
        const double ds=length/steps;
        double low=height(a),high=low,peak=0.,cost=length;
        for (int k=1;k<=steps;++k) {
            const double h=height(glm::mix(a,b,double(k)/steps));
            low=std::max(low-limit*ds,h);
            high=std::min(high+limit*ds,h);
            const double gap=std::max(low-h,h-high);
            peak=std::max(peak,gap);
            cost+=ds*glm::smoothstep(70.,360.,gap)*10.;
        }
        return cost+90.*std::max(peak-120.,0.);
    }

    std::vector<Point> detour(Point a,Point b,double margin,double limit=0.) const {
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
                    const double previous=prior<0 ? 0. : cost[prior];
                    if (previous+glm::distance(p,q)>=cost[to] || !dry(p,q,margin,700.)) continue;
                    const double next=previous+costOverLand(p,q,limit);
                    if (next>=cost[to]) continue;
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
                std::vector<double> distance(via.size());
                for (std::size_t i=1;i<via.size();++i)
                    distance[i]=distance[i-1]+costOverLand(via[i-1],via[i],limit);
                std::vector<Point> result{a};
                for (std::size_t i=0;i+1<via.size();) {
                    auto j=via.size()-1;
                    while (j>i+1 && (!dry(via[i],via[j],margin,650.) ||
                        costOverLand(via[i],via[j],limit)>1.08*(distance[j]-distance[i]))) --j;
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
    double shore(Point p) const { return land_.shore(p); }

    bool inside(Point p) const {
        return glm::all(glm::greaterThanEqual(p,min_)) && glm::all(glm::lessThanEqual(p,max_));
    }

    bool dry(Point a,Point b,double margin,double pitch) const {
        if (!inside(a) || !inside(b) || !clearOfSites(a,b,margin)) return false;
        const int n=std::max(1,int(std::ceil(glm::distance(a,b)/pitch)));
        for (int i=1;i<=n;++i) if (land_.shore(glm::mix(a,b,double(i)/n))<margin) return false;
        return true;
    }

    std::vector<Point> route(Point a,Point b,double margin,double limit=0.) const {
        const bool direct=dry(a,b,margin,600.);
        if (direct && costOverLand(a,b,limit)<glm::distance(a,b)+18000.) return {a,b};
        auto path=detour(a,b,margin,limit);
        if (path.empty() && direct) return {a,b};
        return path;
    }
};

}
