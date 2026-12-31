#pragma once

#include "ridge_sites.hpp"
#include "ridge_profile.hpp"

#include <unordered_map>

namespace town::mountain::ridge {

class Clearance {
    struct Line {
        Point a,b;
        double room;
        std::size_t road;
    };
    static constexpr double bin=192.;
    std::unordered_map<std::uint64_t,std::vector<Line>> obstacles_;
    const Site& site_;
    static glm::ivec2 cell(Point p) { return glm::ivec2(glm::floor(p/bin)); }
    static std::uint64_t key(glm::ivec2 p) { return grid::pack(p.x,p.y); }

    void mark(Survey& survey,Point a,Point b,double room,double pitch,std::size_t road) {
        const auto start=cell(glm::min(a,b)-room),end=cell(glm::max(a,b)+room);
        for (int z=start.y;z<=end.y;++z) for (int x=start.x;x<=end.x;++x)
            obstacles_[grid::pack(x,z)].push_back({a,b,room,road});
        const int n=std::max(1,int(std::ceil(glm::distance(a,b)/(pitch*.43))));
        const bool branch=road==site_.a.road || road==site_.b.road;
        for (int k=0;k<=n;++k) {
            const auto p=glm::mix(a,b,double(k)/n);
            const bool exit=branch &&
                std::min(glm::distance(p,site_.a.p),glm::distance(p,site_.b.p))<pitch*1.33;
            survey.block(p,room+pitch*(exit?.26:.71));
        }
    }

public:
    Clearance(const Plan& plan,const Site& site,Survey& survey,double pitch):site_(site) {
        const auto& net=plan.roads();
        const auto mid=(site.a.p+site.b.p)*.5;
        const double radius=glm::distance(site.a.p,site.b.p)*.5+site.width+2450.;
        for (std::size_t i=0;i<net.roads.size();++i) {
            if (!net.near(i,mid,radius)) continue;
            const auto& r=net.roads[i];
            const double room=r.halfCorridor()+23.;
            for (std::size_t k=1;k<r.pts.size();++k) {
                const auto a=r.pts[k-1],b=r.pts[k];
                if (segmentDistance(mid,a,b)>radius) continue;
                mark(survey,a,b,room,pitch,i);
            }
        }
        const int outgoing=site.a.terminal ? net.roads[site.a.road].hood : -1;
        for (std::size_t i=0;i<plan.hoods().size();++i) {
            const auto& t=plan.hoods()[i];
            if (int(i)!=outgoing && glm::distance(t.centre,mid)<radius+t.reach)
                survey.block(t.centre,t.reach*1.22+65.+pitch*.57);
        }
        for (const Track& farm:plan.tracksIn(mid-radius,mid+radius)) {
            if (farm.pts.empty()) continue;
            survey.block(farm.pts.front(),110.+pitch*.66);
            for (std::size_t i=1;i<farm.pts.size();++i)
                mark(survey,farm.pts[i-1],farm.pts[i],29.,pitch,net.roads.size());
        }
    }

    bool clear(const Plan& plan,const std::vector<Point>& path,const Grade& grade,
               const Railway* reserve=nullptr) const {
        std::unordered_map<std::uint64_t,std::vector<std::size_t>> visited;
        for (std::size_t k=0;k<path.size();++k) {
            const auto p=path[k];
            const auto here=cell(p);
            if (auto found=obstacles_.find(key(here));found!=obstacles_.end()) {
                for (const auto& item:found->second) {
                    if (segmentDistance(p,item.a,item.b)>=item.room) continue;
                    if ((item.road==site_.a.road && glm::distance(p,path.front())<72.) ||
                        (item.road==site_.b.road && glm::distance(p,path.back())<72.)) continue;
                    return false;
                }
            }
            for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
                auto it=visited.find(key(here+glm::ivec2(x,z)));
                if (it==visited.end()) continue;
                for (auto prev:it->second) {
                    if (prev+18>=k) continue;
                    const auto d=p-path[prev];
                    const double separation=glm::dot(d,d);
                    if (separation<31.*31.) return false;
                    // The lower arm of a switchback must not excavate
                    // the upper road. Allow for the width of the cutting,
                    // the far shoulder and the terrain samples beside it.
                    constexpr auto reach=terrain::Cut::kReach+12.;
                    if (separation>reach*reach) continue;
                    const auto delta=std::abs(grade.profile.baseHeight(grade.arc[k])-
                                              grade.profile.baseHeight(grade.arc[prev]));
                    const double room=kPassWidth+kMountainApron+7.+kPassBatter*delta;
                    if (separation<room*room) return false;
                }
            }
            visited[key(here)].push_back(k);
            if (reserved(plan,p,reserve)) return false;
        }
        return true;
    }
};

}
