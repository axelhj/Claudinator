#pragma once
#include "village_access.hpp"
#include "parking_sites.hpp"
#include "province.hpp"
#include "seafront.hpp"

namespace town {
inline constexpr double kServiceDrive=18000.; // Thirty minutes at a conservative 36 km/h.

inline std::vector<RoadStop> serviceSites(const Plan& plan) {
    const auto& net=plan.roads();
    std::vector<RoadStop> stops;
    struct Option { std::size_t road,segment; glm::dvec2 p; double length; int a,b; };
    const auto locate=[&](const Option& o,double sign,int alternative=-1)->std::optional<RoadStop>{
        const auto& road=net.roads[o.road];
        const auto axis=sign*glm::normalize(road.pts[o.segment]-road.pts[o.segment-1]);
        const glm::dvec2 front(-axis.y,axis.x);
        const auto centre=o.p-front*(road.halfCorridor()+29.);
        if(plan.nearRail(centre,58.) || plan.onAirfield(centre,65.) || plan.onHarbour(centre,56.) ||
           plan.waterReserved(centre,52.) || plan.island().shore(centre)<65. ||
           plan.trackDistance(centre,60.)<53. || glm::distance(centre,farmAt(plan.seed(),centre).site)<90.) return {};
        for(const auto& hood:plan.hoods()) if(glm::distance(centre,hood.centre)<hood.reach+60.) return {};
        for(int i=0;i<int(stops.size());++i) if(i!=alternative && stops[i].fallbackFor<0 &&
            glm::distance(stops[i].centre,centre)<(alternative<0?3200.:2100.)) return {};
        const auto arc=arcLength(road,o.p);
        for(const auto& v:net.viaducts)
            if(v.road==o.road && (v.over(arc) || (plan.frame().streaming &&
                (v.over(arc-45.) || v.over(arc+45.))))) return {};
        const auto& land=plan.island();
        const auto roadY=[&](glm::dvec2 p) { return surfaceHeight(land,net,int(o.road),p)+.045+kLayerLift*road.layer; };
        const double y=roadY(o.p);
        double lo=y,hi=y;
        for(double x:{-42.,0.,42.,-21.,21.}) for(double z:{-22.,22.,0.,-11.,11.}) {
            const double h=land.ground(centre+axis*x+front*z);
            if(h<1. || h>y+.92 || h<y-3.) return {};
            hi=std::max(hi,h); lo=std::min(lo,h);
        }
        RoadStop stop{centre,front,o.road,o.segment,float(hi+.14),float(lo-.55),{}};
        for(int i=0;i<4;++i) {
            const auto q=o.p+axis*double(kEntries[i]);
            const auto edge=q-front*(road.halfCorridor()-.2);
            const auto s=closestOnSegment(q,road.pts[o.segment-1],road.pts[o.segment]);
            if(glm::distance(s,q)>.01) {
                const auto k=glm::distance(s,road.pts[o.segment-1])<.1 ? o.segment-1:o.segment+1;
                if(k<1 || k>=road.pts.size() || segmentDistance(q,road.pts[k-1],road.pts[k])>.16) return {};
            }
            stop.joins[i]=float(roadY(road.grade?q:edge)-stop.base+.015);
            if(std::abs(stop.joins[i])>1.1) return {};
        }
        // Avoid instantiating every remote layout during world creation.
        // Streamed minor roads and plots are checked in the owning cell.
        for(std::size_t k=0;k<net.roads.size();++k) if(net.near(k,centre,65.) &&
            !footprintClearOfRoad(centre,front,{44.,24.},net.roads[k])) return {};
        const auto c=grid::cellAt(centre.x,centre.y);
        for(int dz=-1;dz<=1;++dz) for(int dx=-1;dx<=1;++dx)
            for(auto index:plan.plotsIn({c.x+dx,c.z+dz})) {
                const auto& plot=plan.plots()[index];
                if(stop.contains(plot.centre,.5*glm::length(plot.size)+3.)) return {};
            }
        stop.fallbackFor=alternative;
        return stop;
    };
    if (plan.frame().streaming) {
        // The coastal road has a reserved service frontage. Use the same
        // four driveway elevations and parking layout as inland stops.
        const auto& walks=plan.waterfronts();
        for (unsigned id=0;id<walks.size();++id) {
            const auto* walk=walks.ocean(id);
            if (!walk || walk->boulevard()) continue;
            const auto& mid=walk->ring[walk->ring.size()/2];
            const auto p=mid.edge(kBeachRoadOffset);
            for (std::size_t i=0;i<net.roads.size();++i) {
                if (!net.roads[i].seafront || !net.near(i,p,1.)) continue;
                const auto& pts=net.roads[i].pts;
                for (std::size_t j=1;j<pts.size();++j) {
                    if (segmentDistance(p,pts[j-1],pts[j])>.01) continue;
                    const auto axis=pts[j]-pts[j-1];
                    const double sign=glm::dot(glm::dvec2(-axis.y,axis.x),mid.outward)<0. ? 1. : -1.;
                    if (auto stop=locate({i,j,p,glm::length(axis),0,0},sign)) stops.push_back(*stop);
                }
            }
        }
        for (std::size_t i=0;i<net.roads.size();++i) {
            const auto& r=net.roads[i];
            if (!r.continental || r.slip || r.dirt || r.pts.size()<2) continue;
            const auto& pts=r.pts;
            const auto key=JunctionKey(pts.front());
            Rng random(rng::hash(plan.seed(),0xFEA8,key.x,key.z));
            const bool motorway=r.kind==RoadKind::Highway;
            const double interval=motorway ? 35200. : 45600.;
            double wanted=random.uniform(.27f,.72f)*interval;
            double arc=0.;
            for (std::size_t j=1;j<pts.size();++j) {
                const double length=glm::distance(pts[j-1],pts[j]);
                const auto from=arc;
                arc+=length;
                // Subdividing a straight frontage must not erase the
                // service area. The four driveway corners in locate()
                // are checked against the adjacent chords as well.
                if (length<26.5 || arc<wanted) continue;
                const auto axis=glm::normalize(pts[j]-pts[j-1]);
                const auto p=pts[j-1]+axis*(length>=86. ? std::clamp(wanted-from,43.,length-43.) : .5*length);
                const auto d=glm::abs(p-province::centre(province::cell(p)));
                if (std::max(d.x,d.y)>province::span*.5-2100.) continue;
                const Option o{i,j,p,length,-1,-1};
                const double sign=random.chance(.5f) ? 1. : -1.;
                auto site=locate(o,sign);
                if (!site) site=locate(o,-sign);
                if (!site) {
                    wanted=arc+650.;
                    continue;
                }
                stops.push_back(*site);
                wanted=arc+random.uniform(.76f,1.27f)*interval;
            }
        }
        return stops;
    }
    const RuralNetwork g(plan);
    std::vector<double> distance(g.nodes.size(),1e20);
    std::vector<Option> options;
    for(std::size_t i=0;i<net.roads.size();++i) {
        const auto& r=net.roads[i];
        if(r.hood>=0 || r.kind!=RoadKind::Arterial || r.dirt || r.slip || r.sidewalk>0.) continue;
        for(std::size_t j=1;j<r.pts.size();++j) {
            const auto a=r.pts[j-1],b=r.pts[j];
            if(glm::distance(a,b)<35.) continue;
            options.push_back({i,j,(a+b)*.5,glm::distance(a,b),g.ids.at(JunctionKey(a)),g.ids.at(JunctionKey(b))});
        }
    }
    for(int id:g.villages) {
        if(distance[id]<=kServiceDrive) continue;
        const auto p=g.nodes[id].p;
        glm::dvec2 mid=p;
        int n=1;
        for(int j:g.villages) if(j!=id && glm::distance(g.nodes[j].p,p)<16000.) {
            mid+=g.nodes[j].p;
            ++n;
        }
        if(n==1) continue; // An isolated farm hamlet keeps its local shops.
        mid/=double(n);
        std::vector<std::pair<double,int>> ranked;
        for(int i=0;i<int(options.size());++i) {
            const auto& o=options[i];
            const double d=glm::distance(o.p,p);
            if(d>14500.) continue;
            ranked.emplace_back(glm::distance(o.p,mid)+.35*d+(o.length<90.?1200.:0.),i);
        }
        std::sort(ranked.begin(),ranked.end());
        int probes=0;
        for(auto pair:ranked) {
            if(++probes>320 || distance[id]<=kServiceDrive) break;
            const auto& o=options[pair.second];
            if(distance[o.a]<4200.) continue;
            for(double sign:{1.,-1.}) {
                const auto stop=locate(o,sign);
                if(!stop) continue;
                auto next=distance;
                g.relax(next,{{o.length*.5,o.a},{o.length*.5,o.b}},kServiceDrive);
                if(next[id]>kServiceDrive) break;
                const int index=int(stops.size());
                stops.push_back(*stop);
                // Keep a short list on the same road. Only the first unobstructed
                // option is built, even if adjacent cells stream independently.
                for(int offset:{0,1,-1,2,-2,3,-3}) {
                    if(int(stops.size())>=index+4) break;
                    const int j=pair.second+offset;
                    if(j<0 || j>=int(options.size()) || options[j].road!=o.road ||
                       glm::distance(options[j].p,o.p)>400.) continue;
                    for(double side:{-sign,sign}) {
                        if(!offset && side==sign) continue;
                        const auto backup=locate(options[j],side,index);
                        if(backup) { stops.push_back(*backup); break; }
                    }
                }
                distance.swap(next);
                break;
            }
        }
    }
    return stops;
}
}
