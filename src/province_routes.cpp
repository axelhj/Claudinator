#include "province_routes.hpp"

#include "intercity.hpp"
#include "province_path.hpp"
#include "rng.hpp"

#include <numeric>

namespace town::province {
namespace {

struct Terminal {
    Point at;
    bool edge=false,fast=false;
    int population=0;
};
struct Edge { int a,b; double distance; };

void append(RoadNet& net,std::vector<Point> pts,double width,bool highway,int town=-1) {
    if (pts.size()<2) return;
    auto& r=net.roads.emplace_back(highway ? RoadKind::Highway : RoadKind::Arterial,width,0.,-1,false,
                                  std::move(pts),0,town);
    r.continental=true;
    r.intercity=highway || width>=kIntercityArterialWidth;
}

std::vector<Terminal> terminals(const Sketch& area,const Survey& survey,
                                const std::vector<Airfield>& fields,RoadNet& net) {
    std::vector<Terminal> result;
    for (const auto& outlet:area.outlets) {
        const auto p=outlet.at;
        // Approach shared gates squarely on both sides. The grade solver
        // pins both roads to exactly the same terrain height at the seam.
        const auto q=p-outlet.outward*768.;
        if (!survey.dry(p,q,10.,80.)) continue;
        append(net,{p,q},outlet.highway ? kHighwayWidth : kCountryWidth,outlet.highway);
        result.push_back({q,true,outlet.highway});
    }
    for (const auto& t:area.settlements) {
        if (t.town<0) continue;
        Point q=t.anchor;
        // Branch outside the occupied blocks. Reserve the full carriageway
        // between a public street node and the first countryside junction.
        const auto delta=t.anchor-t.centre;
        const double sign=delta.x<0. ? -1. : 1.;
        for (auto out:{Point(sign,0.),Point(0.,-1.),Point(0.,1.)}) {
            const auto p=t.anchor+out*384.;
            if (!survey.dry(t.anchor,p,10.,48.)) continue;
            q=p;
            append(net,{t.anchor,q},kCountryWidth,false,t.town);
            break;
        }
        result.push_back({q,false,false,t.population});
    }
    for (int k:area.airfields) {
        const auto& f=fields[k];
        const auto gate=f.gate(),exit=f.accessEnd();
        const auto start=f.at(kGateU,f.apronTo()+65.);
        const auto control=exit-f.side*135.;
        std::vector<Point> approach{gate,start};
        for (int i=1;i<=16;++i) {
            const double t=i/16.,s=1.-t;
            approach.push_back(start*(s*s*s)+(start+f.side*135.)*(3.*s*s*t)+control*(3.*s*t*t)+exit*(t*t*t));
        }
        append(net,std::move(approach),10.,false);
        result.push_back({exit,false,false,20000});
    }
    return result;
}

// Long waves on the motorway, shorter and less regular bends on the
// country feeders. Keep each junction on the surveyed point and tangent.
void chord(std::vector<Point>& line,Point end,bool fast,std::uint64_t seed,double strength) {
    const auto a=line.back();
    const double length=glm::distance(a,end);
    if (length<.001) return;
    const auto n=side((end-a)/length);
    Rng rng(seed);
    const double phase=rng.uniform(-3.f,3.f);
    const double wave=fast ? rng.uniform(3600.f,6200.f) : rng.uniform(920.f,1690.f);
    const double height=strength*std::min(length*.024,wave*(fast ? .024 : .033));
    const int steps=std::max(1,int(std::ceil(length/(fast ? 260. : 122.))));
    for (int k=1;k<steps;++k) {
        const double t=double(k)/steps,s=length*t;
        const double ease=glm::smoothstep(0.,std::min(wave,length*.5),std::min(s,length-s));
        const double angle=6.28318530718*s/wave;
        const double offset=.68*std::sin(angle+phase)+1.2*std::sin(.43*angle-phase)+.28*std::sin(1.37*angle);
        line.push_back(glm::mix(a,end,t)+n*(offset*height*ease));
    }
    line.push_back(end);
}

std::vector<Point> smooth(const std::vector<Point>& path,bool fast,std::uint64_t seed,double strength) {
    std::vector<Point> out{path.front()};
    for (std::size_t k=1;k+1<path.size();++k) {
        const auto p=path[k],a=path[k-1],b=path[k+1];
        const double radius=std::min({(fast ? 1800. : 900.)*strength,
                                      glm::distance(p,a)*.29,glm::distance(p,b)*.29});
        if (radius<1.) { chord(out,p,fast,seed+k,0.); continue; }
        const auto from=p+glm::normalize(a-p)*radius,to=p+glm::normalize(b-p)*radius;
        chord(out,from,fast,seed+k,strength);
        for (int j=1;j<=16;++j) {
            const double t=double(j)/16.;
            out.push_back(glm::mix(glm::mix(from,p,t),glm::mix(p,to,t),t));
        }
    }
    chord(out,path.back(),fast,seed,strength);
    return out;
}

void connect(const Survey& survey,const Sketch& area,RoadNet& net,const std::vector<Terminal>& stops) {
    const int size=int(stops.size());
    std::vector<int> parent(size);
    std::iota(parent.begin(),parent.end(),0);
    const auto root=[&](int i) {
        while (i!=parent[i]) i=parent[i];
        return i;
    };
    std::vector<Edge> edges;
    for (int i=0;i<size;++i) for (int j=i+1;j<size;++j) {
        const auto d=glm::distance(stops[i].at,stops[j].at);
        if (d<.01) parent[root(i)]=root(j);
        else edges.push_back({i,j,d});
    }
    std::stable_sort(edges.begin(),edges.end(),[](auto a,auto b){return a.distance<b.distance;});
    for (bool trunk:{true,false}) for (auto [i,j,d]:edges) {
        if (root(i)==root(j)) continue;
        const auto& a=stops[i];
        const auto& b=stops[j];
        const bool fast=a.fast && b.fast;
        if (fast!=trunk) continue;
        const auto via=survey.route(a.at,b.at,fast ? 35. : 18.);
        if (via.empty()) continue;
        const bool major=a.edge || b.edge || (a.population>8000 && b.population>8000);
        const auto seed=rng::hash(area.id,i,j,0x5550);
        for (double strength:{1.,.22,0.}) {
            auto line=smooth(via,fast,seed,strength);
            bool clear=true;
            for (std::size_t k=1;k<line.size();++k) {
                if (survey.dry(line[k-1],line[k],fast ? 14. : 9.,145.)) continue;
                clear=false;
                break;
            }
            if (!clear) continue;
            const double width=fast ? kHighwayWidth : major ? kIntercityArterialWidth :
                               (6.2+.22*double(seed%9));
            append(net,std::move(line),width,fast);
            parent[root(i)]=root(j);
            break;
        }
    }
}

}

void buildRoutes(const Plan& plan,std::span<const Sketch> sketches,terrain::Island& land,RoadNet& net) {
    for (const auto& area:sketches) {
        const Survey survey(land,area,plan.airfields());
        auto nodes=terminals(area,survey,plan.airfields(),net);
        connect(survey,area,net,nodes);
    }
}

}
