#pragma once

#include "pond_sites.hpp"

namespace town::province::rivers {

constexpr double pitch=span*.25;
constexpr double step=118.;

struct Basin {
    terrain::Pond lake;
    std::vector<terrain::RiverReach> reaches;
};

inline Point rotate(Point d,double a) {
    return d*std::cos(a)+Point(-d.y,d.x)*std::sin(a);
}

// Trace from the low end towards a spring. The pre-existing drainage
// slope dictates direction, with inertia to keep the valley sinuous.
// The two starting banks are on opposite ends of the lake. A river
// stays in its own half and within its own survey square.
inline void tributary(const Plan& plan,const pond_sites::Clearances& clearance,Point tile,
                      Basin& basin,double sign,std::uint64_t id) {
    const auto& lake=basin.lake;
    Point along=lake.axis*sign;
    const auto mouth=lake.edge({sign,0.});
    const auto& land=plan.island();
    Rng r(id);
    const double width=r.uniform(12.f,29.f);
    const double target=r.uniform(.002f,.011f);
    const double phase=r.uniform(0.f,6.283f);
    const int count=r.range(65,174);
    std::vector<terrain::RiverPoint> path{{mouth,lake.surface,width}};
    for (int i=1;i<=count;++i) {
        const auto& from=path.back();
        const double wave=.22*std::sin(i*.33+phase)+.10*std::sin(i*.12);
        double best=1.e10;
        terrain::RiverPoint next{};
        // Rise gradually in a wide valley. A cliff or road can turn a
        // channel but never move a bridge, runway, railway or a village.
        for (int j=-2;j<=2;++j) {
            const double turn=wave+j*.265;
            const auto dir=rotate(along,turn);
            if (glm::dot(dir,lake.axis)*sign<.26) continue;
            const auto p=from.position+dir*step;
            const auto d=glm::abs(p-tile);
            if (std::max(d.x,d.y)>pitch*.5-390.) continue;
            const double h=land.groundBeforeRoadCuts(p);
            const double rise=h-from.surface-.64;
            if (rise< -2.8 || rise>14.) continue;
            const double score=std::abs(rise-step*target)+.36*std::abs(j)+.34*std::abs(turn);
            if (score>=best || !clearance.clear(p,135.) || plan.waterReserved(p,118.) ||
                plan.onAirfield(p,250.) || plan.onHarbour(p,200.) ||
                !pond_sites::ruralTile(plan,p,175.)) continue;
            best=score;
            const double scale=1.-.61*double(i)/count;
            const double pool=1.+.11*std::sin(i*.19+phase)+.065*std::sin(i*.63);
            next={p,from.surface+std::max(.044,rise),std::max(5.5,width*scale*pool)};
        }
        if (best>=1.e10) break;
        along=(next.position-from.position)/step;
        path.push_back(next);
    }
    if (path.size()<19) return;
    // The survey runs upstream and can stop early at an obstacle. Size
    // the headwater from the actual source, never the intended length.
    const auto ramp=std::min<std::size_t>(path.size()/2,24);
    const double spring=r.uniform(1.2f,2.1f);
    for (std::size_t i=0;i<ramp;++i) {
        auto& point=path[path.size()-1-i];
        point.halfWidth=glm::mix(spring,point.halfWidth,glm::smoothstep(0.,double(ramp),double(i)));
    }
    // Follow the last valley uphill at a stream's shorter stride. The
    // brook and river share one surveyed junction and the same water
    // level, so the receiving channel can never start with a dry gap.
    const int steps=r.range(8,21);
    for (int i=1;i<=steps;++i) {
        const auto& from=path.back();
        const auto axis=rotate(along,r.uniform(-.37f,.37f));
        const auto p=from.position+axis*41.;
        const auto delta=glm::abs(p-tile);
        if (glm::dot(axis,lake.axis)*sign<.15 || std::max(delta.x,delta.y)>pitch*.5-390. ||
            !clearance.clear(p,75.) || plan.waterReserved(p,68.) || plan.onAirfield(p,180.) ||
            plan.onHarbour(p,150.) || !pond_sites::ruralTile(plan,p,78.)) break;
        const double rise=land.groundBeforeRoadCuts(p)-from.surface-.6;
        if (rise< -1.6 || rise>5.5) break;
        path.push_back({p,from.surface+std::max(.03,rise),spring*(1.-.23*i/steps)});
        along=axis;
    }
    for (std::size_t k=path.size()-1;k>0;--k)
        basin.reaches.push_back({rng::hash(id,0xF137,k),path[k],path[k-1],terrain::Watercourse::Stream});
}

inline Basin survey(const Plan& plan,const pond_sites::Clearances& clearance,Key key) {
    const auto salt=rng::hash(plan.seed(),0x7524,key.x,key.y);
    Rng r(salt);
    Basin basin;
    const auto tile=(Point(key)+.5)*pitch;
    for (int i=0;i<5;++i) {
        const auto p=tile+Point{r.uniform(-.27f,.27f),r.uniform(-.27f,.27f)}*pitch;
        const double angle=r.uniform(0.f,6.283f);
        const auto axis=Point(std::cos(angle),std::sin(angle));
        auto lake=pond_sites::make(r,axis,r.uniform(490.f,1430.f),false);
        lake.centre=p;
        lake.half.y*=r.uniform(.35f,.86f);
        lake.inlet=r.uniform(.09f,.33f)*(r.chance(.5f) ? -1.f : 1.f);
        lake.blend=std::clamp(.24*lake.half.x,130.,290.);
        lake.depth=std::min(32.f,float(lake.half.y*.13));
        if (lake.half.y>172. && r.chance(.38f)) lake.islet=std::clamp(.16*lake.half.y,32.,69.);
        if (lake.islet>0.) lake.inlet*=.49f;
        const auto reach=lake.reach()+84.;
        if (plan.island().shore(p)<reach || !clearance.clear(p,reach) ||
            !pond_sites::ruralTile(plan,p,reach) || !pond_sites::excavate(plan,lake)) continue;
        basin.lake=lake;
        tributary(plan,clearance,tile,basin,-1.,rng::hash(salt,127));
        if (basin.reaches.empty() || r.chance(.36f))
            tributary(plan,clearance,tile,basin,1.,rng::hash(salt,128));
        break;
    }
    return basin;
}

inline void install(const Plan& plan,const pond_sites::Clearances& clearance,terrain::Island& land,const town::Survey* job) {
    if (!plan.frame().streaming) return;
    const auto [low,high]=province::range(plan.frame(),pitch,{});
    const auto size=high-low;
    std::vector<Basin> basins(std::size_t(size.x*size.y));
    planBatch<48>(basins.size(),[&](std::size_t index) {
        if (job && job->cancelled()) return;
        basins[index]=survey(plan,clearance,low+Key(int(index)%size.x,int(index)/size.x));
    });
    if (job) job->check();
    const auto old=land.ponds().all();
    std::vector<terrain::Pond> lakes(old.begin(),old.end());
    std::vector<terrain::RiverReach> channels;
    for (const auto& b:basins) {
        if (b.lake.surface<=0.) continue;
        lakes.push_back(b.lake);
        channels.insert(channels.end(),b.reaches.begin(),b.reaches.end());
    }
    land.setPonds(std::move(lakes));
    land.setWatershed(terrain::Watershed(std::move(channels)));
}

}
