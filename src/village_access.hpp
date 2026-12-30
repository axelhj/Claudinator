#pragma once
#include "plan.hpp"
#include "junction.hpp"
#include "intercity.hpp"
#include "village_links.hpp"
#include "village_approaches.hpp"
#include <queue>

namespace town {

// Use the road vertices actually shared by the final network. An overpass
// without an exit has no shared vertex. Slip roads are directional.
struct RuralNetwork {
    struct Node {
        glm::dvec2 p;
        std::vector<std::pair<int,double>> back{};
        bool motorway=false;
    };
    std::vector<Node> nodes;
    std::vector<int> villages;
    JunctionMap<int> ids;
    explicit RuralNetwork(const Plan& plan) {
        const auto& roads=plan.roads().roads;
        const auto id=[&](glm::dvec2 p) {
            const auto [it,added]=ids.emplace(JunctionKey(p),int(nodes.size()));
            if(added) nodes.push_back({p});
            return it->second;
        };
        std::vector<std::pair<double,int>> entries(plan.towns().size(),{1e20,-1});
        for(const auto& r:roads) {
            const bool village=r.town>=0 && std::size_t(r.town)<entries.size() && plan.towns()[r.town].village;
            int last=-1;
            for(const auto p:r.pts) {
                const int k=id(p);
                auto& node=nodes[k];
                if(r.kind==RoadKind::Highway) node.motorway=true;
                if(village) entries[r.town]=std::min(entries[r.town],std::pair{glm::distance(plan.towns()[r.town].centre,p),k});
                if(last>=0 && k!=last) {
                    const double len=glm::distance(nodes[last].p,p);
                    node.back.emplace_back(last,len);
                    if(!r.slip) nodes[last].back.emplace_back(k,len);
                }
                last=k;
            }
        }
        for(const auto& e:entries) if(e.second>=0) villages.push_back(e.second);
    }
    using Cost=std::pair<double,int>;
    void relax(std::vector<double>& dist,const std::vector<Cost>& starts,double limit=1e20) const {
        std::priority_queue<Cost,std::vector<Cost>,std::greater<Cost>> q;
        for(auto [d,k]:starts) if(d<dist[k]) q.emplace(dist[k]=d,k);
        while(!q.empty()) {
            const auto [d,i]=q.top(); q.pop();
            if(d>dist[i]) continue;
            for(auto [k,len]:nodes[i].back)
                if(d+len<dist[k] && d+len<=limit) q.emplace(dist[k]=d+len,k);
        }
    }
    std::vector<double> motorwayDistance() const {
        std::vector<Cost> sources;
        for(int i=0;i<int(nodes.size());++i) if(nodes[i].motorway) sources.emplace_back(0.,i);
        std::vector<double> dist(nodes.size(),1e20);
        relax(dist,sources);
        return dist;
    }
};

inline void villageAccess(const Plan& plan,RoadNet& net) {
    const auto blocked=blockedVillageAnchors(net);
    joinStrandedVillages(plan,net,blocked);
    const RuralNetwork g(plan);
    auto cost=g.motorwayDistance();
    auto order=g.villages;
    std::stable_sort(order.begin(),order.end(),[&](int a,int b){return cost[a]>cost[b];});
    struct End { glm::dvec2 p,dir; int id; };
    std::vector<End> through,approach;
    for(const auto& r:net.roads) {
        if(r.hood>=0 || r.dirt || r.slip || (r.kind!=RoadKind::Highway && r.kind!=RoadKind::Arterial)) continue;
        for(std::size_t i=1;i+1<r.pts.size();++i) {
            const auto a=r.pts[i-1],p=r.pts[i],b=r.pts[i+1];
            if(glm::distance(p,a)<22. || glm::distance(p,b)<22. || glm::distance(a,b)<35.) continue;
            if (blocked.contains(JunctionKey(p))) continue;
            (r.kind==RoadKind::Highway?through:approach).push_back({p,glm::normalize(b-a),g.ids.at(JunctionKey(p))});
        }
    }
    std::stable_sort(through.begin(),through.end(),[](auto a,auto b){return a.p.x<b.p.x;});
    // A belt of villages may lie on the far side of the railway from every
    // motorway. Connect its feeder roads lengthwise on that side as well.
    std::vector<End> feeders;
    for(const auto& a:approach) {
        if(cost[a.id]<5500. || cost[a.id]>=1.e19) continue;
        if(std::none_of(g.villages.begin(),g.villages.end(),[&](int k){
            return glm::distance(g.nodes[k].p,a.p)<2100.;
        })) continue;
        if(std::none_of(feeders.begin(),feeders.end(),[&](auto b){return glm::distance(a.p,b.p)<780.;}))
            feeders.push_back(a);
    }
    std::vector<glm::dvec2> served;
    for(const auto village:order) {
        if(cost[village]<9500. || cost[village]>=1e19) continue;
        const auto p=g.nodes[village].p;
        if(std::any_of(served.begin(),served.end(),[&](auto q){return glm::distance(q,p)<5100.;})) continue;
        struct Link { End a,b; double score; };
        std::vector<Link> options;
        for(const auto& a:approach) {
            const double start=glm::distance(a.p,p);
            if(start<650. || start>3200. || cost[a.id]>cost[village]+3500.) continue;
            auto it=std::lower_bound(through.begin(),through.end(),a.p.x-26000.,[](auto v,double x){return v.p.x<x;});
            for(;it!=through.end() && it->p.x<=a.p.x+26000.;++it) {
                const auto& b=*it;
                const double len=glm::distance(a.p,b.p);
                if(len<850. || len>26000. || len+start>cost[village]*.95) continue;
                const auto dir=(b.p-a.p)/len;
                const auto skew=std::max(std::abs(glm::dot(dir,a.dir)),std::abs(glm::dot(dir,b.dir)));
                if(skew<.91) options.push_back({a,b,len+start+skew*1500.});
            }
        }
        std::stable_sort(options.begin(),options.end(),[](auto a,auto b){return a.score<b.score;});
        if(options.size()>16) options.resize(16);
        std::vector<Link> alternatives;
        for(const auto& a:feeders) {
            if(glm::distance(a.p,p)>2400. || cost[a.id]<5400.) continue;
            for(const auto& b:feeders) {
                const double len=glm::distance(a.p,b.p);
                if(len<6400. || len>16200. || cost[b.id]<4400.) continue;
                const auto dir=(b.p-a.p)/len;
                const auto skew=std::max(std::abs(glm::dot(dir,a.dir)),std::abs(glm::dot(dir,b.dir)));
                if(skew<.82) alternatives.push_back({a,b,len*.5+glm::distance(a.p,p)+skew*2000.});
            }
        }
        std::stable_sort(alternatives.begin(),alternatives.end(),[](auto a,auto b){return a.score<b.score;});
        if(alternatives.size()>16) alternatives.resize(16);
        options.insert(options.end(),alternatives.begin(),alternatives.end());
        for(const auto& link:options) {
            const auto a=link.a.p,b=link.b.p;
            const double len=glm::distance(a,b);
            const int count=int(std::ceil(len/150.));
            const auto dir=glm::normalize(b-a);
            const glm::dvec2 side(-dir.y,dir.x);
            std::vector<glm::dvec2> path{a};
            double last=plan.island().ground(a);
            for(int i=1;i<=count;++i) {
                const double t=double(i)/count;
                const auto q=i==count?b:glm::mix(a,b,t)+side*(std::sin(6.2831853*t)*len*.015);
                const auto mid=(q+path.back())*.5;
                const double h=plan.island().ground(q);
                if(plan.island().shore(mid)<110. || plan.nearRail(mid,105.) || plan.onAirfield(mid,110.) ||
                   plan.onHarbour(mid,110.) || plan.waterReserved(mid,25.) || std::abs(last-h)>17. ||
                   std::any_of(plan.hoods().begin(),plan.hoods().end(),[&](const auto& hood){
                        return glm::distance(hood.centre,mid)<hood.reach+90.;
                   })) break;
                path.push_back(q);
                last=h;
            }
            if(path.back()!=b) continue;
            const bool highway=len>5500.;
            Road road{highway?RoadKind::Highway:RoadKind::Arterial,highway?kHighwayWidth:kIntercityArterialWidth,0.,-1,false,
                      std::move(path),0,-1};
            road.continental=road.intercity=true;
            net.roads.push_back(std::move(road));
            served.push_back(p);
            g.relax(cost,{{highway?0.:len,link.a.id},{0.,link.b.id}});
            break;
        }
    }
}
}
