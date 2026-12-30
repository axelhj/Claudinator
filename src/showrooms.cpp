#include "plan.hpp"
#include "gen/city_ground.hpp"
#include "parking_sites.hpp"
#include "rng.hpp"

#include <algorithm>
#include <future>

namespace town {
namespace {

bool retail(const Plot& p) {
    return (p.zone==grid::Zone::Downtown || p.zone==grid::Zone::Office) &&
           p.size.x>=20. && p.size.y>=17. && !p.tight && !p.flex && !p.civic && !p.square &&
           !p.news && !p.outline.angular() && p.parking==ParkingUse::None && p.site==PublicSite::None && !gen::isPark(p);
}

// Sample both wheel paths across the full display floor and apron.
// Flat sites let low cars leave without catching a sill on the pavement.
std::optional<ShowroomSite> fit(const Plan& plan,const Plot& p,Showroom kind) {
    const auto& land=plan.island();
    const auto edge=p.centre+p.front*(p.size.y*.5);
    double low=1e9,high=-1e9,entry=1e9;
    for (double x:{-9.,-4.5,0.,4.5,9.}) {
        for (double z:{0.,4.,8.,12.,16.}) {
            const auto q=edge+p.right()*x-p.front*z;
            const auto y=land.ground(q);
            high=std::max(high,y);
            low=std::min(low,y);
            if (z==0.) entry=std::min(entry,y);
            if (low<2. || high-low>.58) return {};
        }
    }
    if (high-entry>.39 || !parkingClearOfRoads(p,plan.roads())) return {};
    return ShowroomSite{p.centre,p.front,p.size.y*.5,float(high+.13),float(low-.45),float(entry+.06),kind};
}

}

void Plan::planShowrooms() {
    const auto count=std::count_if(airfields_.begin(),airfields_.end(),[](const auto& a){return !a.military;});
    const std::size_t target=std::max<std::size_t>(4,count);
    // In regions with just a few large cities, use secondary shopping
    // districts too. Seeded order keeps selections stable across platforms.
    std::vector<glm::ivec2> districts;
    for (const auto& city:metro_.metros()) districts.push_back(layoutAt(city.centre));
    if (districts.size()*5<target) {
        std::vector<glm::ivec2> options;
        for (const auto& [key,tile]:metro_.districts())
            if (districtZone(tile.use)==grid::Zone::Office) options.push_back(tile.cell);
        const auto rank=[&](glm::ivec2 c){ return std::pair(rng::hash(seed(),0x5107,c.x,c.y),grid::pack(c.x,c.y)); };
        std::sort(options.begin(),options.end(),[&](auto a,auto b){return rank(a)<rank(b);});
        for (const auto c:options) {
            if (districts.size()*5>=target) break;
            if (std::find(districts.begin(),districts.end(),c)==districts.end()) districts.push_back(c);
        }
    }
    std::vector<std::shared_ptr<const LayoutTile>> tiles(districts.size());
    const auto fetch=[&](std::size_t start) {
        for (std::size_t i=start;i<districts.size();i+=4) tiles[i]=layout(districts[i]);
    };
    std::vector<std::future<void>> tasks;
    for (unsigned i=1;i<4 && i<districts.size();++i) tasks.push_back(std::async(std::launch::async,fetch,i));
    constexpr Showroom kinds[]{Showroom::Combined,Showroom::Motorcycles,Showroom::Performance,Showroom::Classics};
    const auto reserve=[&](const Plot& p,double separation) {
        if (!retail(p) || showroomIn(grid::cellAt(p.centre.x,p.centre.y))) return false;
        for (const auto& s:showrooms_) if (glm::distance(s.plot,p.centre)<separation) return false;
        const auto site=fit(*this,p,kinds[showrooms_.size()%4]);
        if (!site) return false;
        showroomIndex_.emplace(grid::key(site->cell()),showrooms_.size());
        showrooms_.push_back(*site);
        return true;
    };
    std::vector<const Plot*> local;
    for (const auto& p:plots_) if (retail(p)) local.push_back(&p);
    // Give every retail district a chance independent of the spawn.
    std::stable_sort(local.begin(),local.end(),[&](auto a,auto b) {
        if (island_.planetary()) return rng::hash(seed(),a->seed,0x5107)<rng::hash(seed(),b->seed,0x5107);
        return glm::length(a->centre-grid::kTownCentre)<glm::length(b->centre-grid::kTownCentre);
    });
    for (const auto* p:local) {
        if (showrooms_.size()>=std::max<std::size_t>(4,target/5)) break;
        reserve(*p,showrooms_.size()<4 ? 325. : 2100.);
    }
    fetch(0);
    for (auto& task:tasks) task.get();
    // Give each city a site before adding another marque to the same city.
    for (int pass=0;pass<10 && showrooms_.size()<target;++pass) {
        for (const auto& tile:tiles) if (tile && showrooms_.size()<target)
            for (const auto& p:tile->plots) if (reserve(p,pass<3 ? 540. : 320.)) break;
    }
    for (const auto* p:local) {
        if (showrooms_.size()>=target) break;
        reserve(*p,450.);
    }
}

}
