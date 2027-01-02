#pragma once

#include "plan.hpp"
#include "rng.hpp"

namespace town::archipelago {

// Offshore sites have no connecting roads. Probing deferred mainland road
// cuts here would generate thousands of distant road tiles just to reject sea.
inline bool openSea(const Plan& plan, glm::dvec2 p, double radius) {
    const auto& land=plan.island();
    if (glm::any(glm::greaterThan(glm::abs(p)+radius+130.,plan.bounds().half())) ||
        land.shore(p)>-radius-100. || plan.onHarbour(p,radius+1200.) ||
        plan.nearRail(p,radius+90.) || plan.onAirfield(p,radius+150.) ||
        plan.waterReserved(p,radius+90.)) return false;
    for (int i=0; i<12; ++i) {
        const double a=i*.523598775598299;
        const auto q=p+glm::dvec2(std::cos(a),std::sin(a))*(radius+45.);
        if (land.shore(q)>-42. || land.groundBeforeRoadCuts(q)>-1.) return false;
    }
    return true;
}

inline std::optional<terrain::Landing> landing(const terrain::Island& land,
        const terrain::Islet& island, glm::dvec2 home, std::uint64_t seed) {
    Rng r(seed);
    const auto bearing=home-island.centre;
    const double start=std::atan2(bearing.y,bearing.x)+r.uniform(-.72f,.72f);
    for (int j=0; j<16; ++j) {
        const double a=start+(j%2 ? 1 : -1)*((j+1)/2)*.3926990817;
        const glm::dvec2 out(std::cos(a),std::sin(a)), side(out.y,-out.x);
        double lo=0., hi=island.radius()+1.;
        for (int n=0; n<14; ++n) {
            const double mid=(lo+hi)*.5;
            (island.shore(island.centre+out*mid)>0. ? lo : hi)=mid;
        }
        const auto bank=island.centre+out*lo;
        if (island.exposure(bank) > .01) continue;
        const auto house=bank-out*31.;
        bool clear=true;
        for (double across : {-7.,0.,7.}) for (double along : {-7.,0.,8.})
            if (island.shore(house+out*along+side*across)<18. ||
                island.exposure(house+out*along+side*across)>.01) clear=false;
        if (!clear) continue;
        const auto pier=bank-out*3.;
        const double deck=land.groundBeforeRoadCuts(pier)+.09;
        if (deck<.8 || deck>1.05) continue;
        for (double x : {-1.,1.}) {
            if (land.groundBeforeRoadCuts(pier+side*x)<.64) clear=false;
            for (double d=1.; d<=12.; d+=1.)
                if (land.groundBeforeRoadCuts(pier+side*x+out*d)>deck-.04) clear=false;
        }
        double h=land.groundBeforeRoadCuts(house);
        for (double d=2.; d<=28.; d+=2.) {
            const double next=land.groundBeforeRoadCuts(house+out*d);
            if (next<.72 || std::abs(next-h)>.94) clear=false;
            h=next;
        }
        if (!clear) continue;
        terrain::Landing site{house,out,pier,seed,deck,r.uniform(12.5f,15.5f)};
        for (double x : {-1.65,0.,1.65}) for (double d=-4.; d<=44.; d+=2.)
            if (land.groundBeforeRoadCuts(site.berth()+side*x+out*d)>-1.05) clear=false;
        if (clear) return site;
    }
    return {};
}

struct Cluster {
    glm::dvec2 home;
    std::uint64_t seed;
    std::size_t first, end;
    Rng random;
};

inline Cluster scatterAt(const Plan& plan,const Harbour& port,terrain::IsletGroup& group) {
    const bool local=plan.frame().streaming;
    // Province ports are at least 14.7 km apart and 8.7 km from a seam.
    // An 8 km square holds at most one, so chain IDs and dock seeds stay
    // fixed when other provinces enter or leave the active window.
    constexpr int side=int(kChartSpan/8192.)+1;
    const auto cell=glm::ivec2((port.shore+kChartSpan*.5)/8192.);
    const int base=local ? (cell.y*side+cell.x)*64 : 0;
    const auto seed=local ? rng::hash(plan.seed(),0xC057,base) : plan.seed();
    Rng r(rng::hash(seed,0x151AD));
    const auto first=local ? group.all().size() : 0;
    const std::size_t target=local ? first+r.range(28,48) : 500;
    std::vector<glm::dvec2> centres;
    for (int attempt=0; attempt<(local ? 48 : 800) && group.all().size()<target; ++attempt) {
        const double a=r.uniform(-1.48f,1.48f);
        const double d=local ? r.uniform(3900.f,5700.f) : attempt<8 ? r.uniform(2400.f,5700.f) : r.uniform(4900.f,23500.f);
        const auto centre=port.at(std::sin(a)*d,std::cos(a)*d);
        if (!openSea(plan,centre,280.) || std::any_of(centres.begin(),centres.end(),
            [&](auto p) { return glm::distance(p,centre)<3560.; })) continue;
        const double angle=r.uniform(-3.14f,3.14f);
        const glm::dvec2 u(std::cos(angle),std::sin(angle)), v(-u.y,u.x);
        const int count=local ? r.range(15,27) : r.range(22,43);
        const auto before=group.all().size();
        for (int k=0; k<count*10 && group.all().size()<target && group.all().size()-before<std::size_t(count); ++k) {
            const double t=r.uniform(-1.f,1.f);
            const auto p=centre+u*(1630.*t)+v*(r.uniform(-730.f,730.f)+375.*std::sin(t*3.35));
            const double size=r.uniform();
            const double length=34.+172.*size*size;
            const double width=std::max(23.,length*r.uniform(.42f,.89f));
            const double turn=angle+r.uniform(-.76f,.76f);
            const double height=std::min(width*.29,double(r.uniform(2.6f,37.f)));
            terrain::Islet island{p,{std::cos(turn),std::sin(turn)},{length,width},height,
                                    r.uniform(0.f,6.28f),base+int(centres.size())+1};
            const double radius=island.radius();
            if (local) {
                // Leave room for the freight loops and their alternate
                // routes. The outer bound keeps each cluster in its own
                // province and clear of every neighbouring port's islands.
                const double distance=glm::distance(p,port.shore);
                if (distance<3000.+radius || distance+radius>7000.) continue;
            } else {
                const auto q=port.local(p);
                if (q.y<2750. && std::abs(q.x)<radius+330.) continue;
            }
            if (std::any_of(group.all().begin()+first,group.all().end(),[&](const auto& other) {
                return glm::distance(p,other.centre)<radius+other.radius()+66.;
            }) || !openSea(plan,p,radius)) continue;
            group.add(island);
        }
        if (group.all().size()!=before) centres.push_back(centre);
    }
    return {port.shore,seed,first,group.all().size(),r};
}

inline void scatter(const Plan& plan, terrain::Island& land) {
    if (plan.harbours().empty()) return;
    auto group=land.islets();
    std::vector<Cluster> clusters;
    if (plan.frame().streaming) {
        for (const auto& port:plan.harbours()) clusters.push_back(scatterAt(plan,port,group));
    } else clusters.push_back(scatterAt(plan,plan.harbours().back(),group));
    land.setIslets(std::move(group));
    // Low shoulders on the outer islands receive a
    // single timber house and a footpath, never a mainland street or car.
    auto populated=land.islets();
    for (auto& [home,seed,first,end,r]:clusters) {
        for (auto i=first;i<end;++i) {
            const auto& island=populated.all()[i];
            if (!island.chain || island.half.y<41. || island.height<3. ||
                !r.chance(glm::distance(home,island.centre)>6000. ? .62f : .31f)) continue;
            if (auto site=landing(land,island,home,rng::hash(seed,0xD0C,i-first))) populated.addLanding(*site);
        }
    }
    for (const auto& dock : populated.docks()) {
        const double h=land.groundBeforeRoadCuts(dock.house+dock.out*4.);
        land.level({dock.house,dock.out,{9.,6.},h,7.});
    }
    land.setIslets(std::move(populated));
}

}
