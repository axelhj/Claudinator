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

// Look along sheltered shores first, away from deep-sea swells. Check the
// whole run out of the berth, including room for the largest fishing hull.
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

inline void scatter(const Plan& plan, terrain::Island& land) {
    if (plan.harbours().empty()) return;
    const auto& port=plan.harbours().back();
    auto group=land.islets();
    Rng r(rng::hash(plan.seed(),0x151AD));
    constexpr int target=500;
    std::vector<glm::dvec2> centres;
    // Long broken chains separated by wide expanses of open water. The
    // innermost skerries are visible from the city across its sailing lane.
    for (int attempt=0; attempt<800 && group.all().size()<target; ++attempt) {
        const double a=r.uniform(-1.48f,1.48f);
        const double d=attempt<8 ? r.uniform(2400.f,5700.f) : r.uniform(4900.f,23500.f);
        const auto centre=port.at(std::sin(a)*d,std::cos(a)*d);
        if (!openSea(plan,centre,280.) || std::any_of(centres.begin(),centres.end(),
            [&](auto p) { return glm::distance(p,centre)<3560.; })) continue;
        const double angle=r.uniform(-3.14f,3.14f);
        const glm::dvec2 u(std::cos(angle),std::sin(angle)), v(-u.y,u.x);
        const int count=r.range(22,43);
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
                                    r.uniform(0.f,6.28f),int(centres.size())+1};
            const double radius=island.radius();
            const auto local=port.local(p);
            if (local.y<2750. && std::abs(local.x)<radius+330.) continue;
            if (std::any_of(group.all().begin(),group.all().end(),[&](const auto& other) {
                return glm::distance(p,other.centre)<radius+other.radius()+66.;
            }) || !openSea(plan,p,radius)) continue;
            group.add(island);
        }
        if (group.all().size()!=before) centres.push_back(centre);
    }
    land.setIslets(std::move(group));
    // Low shoulders on the outer islands receive a
    // single timber house and a footpath, never a mainland street or car.
    auto populated=land.islets();
    for (std::size_t i=0; i<populated.all().size(); ++i) {
        const auto& island=populated.all()[i];
        if (!island.chain || island.half.y<41. || island.height<3. ||
            !r.chance(glm::distance(port.shore,island.centre)>6000. ? .62f : .31f)) continue;
        if (auto site=landing(land,island,port.shore,rng::hash(plan.seed(),0xD0C,i))) populated.addLanding(*site);
    }
    // A small level terrace fits the house, front steps and verandah.
    // Blend it back into the hillside well short of the natural foreshore.
    for (const auto& dock : populated.docks()) {
        const double h=land.groundBeforeRoadCuts(dock.house+dock.out*4.);
        land.level({dock.house,dock.out,{9.,6.},h,7.});
    }
    land.setIslets(std::move(populated));
}

}
