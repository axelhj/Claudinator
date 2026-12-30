#include "plan.hpp"
#include "gen/city_ground.hpp"
#include "parking_sites.hpp"
#include "province.hpp"
#include "rng.hpp"

#include <algorithm>
#include <future>
#include <map>
#include <tuple>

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
    constexpr Showroom kinds[]{Showroom::Combined,Showroom::Motorcycles,Showroom::Performance,Showroom::Classics};
    const auto place=[&](const Plot& p,double separation,Showroom kind) {
        if (!retail(p) || showroomIn(grid::cellAt(p.centre.x,p.centre.y))) return false;
        for (const auto& s:showrooms_) if (glm::distance(s.plot,p.centre)<separation) return false;
        const auto site=fit(*this,p,kind);
        if (!site) return false;
        showroomIndex_.emplace(grid::key(site->cell()),showrooms_.size());
        showrooms_.push_back(*site);
        return true;
    };
    if (frame_.streaming) {
        // The neighbouring eight provinces change as the player travels.
        // Quotas, candidate order and vehicle stock belong to one province.
        struct Region {
            int airports=0;
            bool city=false;
            std::vector<const Plot*> lots;
            std::vector<glm::ivec2> districts;
        };
        std::map<std::pair<int,int>,Region> regions;
        const auto area=[&](glm::dvec2 p) -> Region& {
            const auto key=province::cell(p);
            return regions[{key.x,key.y}];
        };
        for (const auto& a:airfields_) if (!a.military) ++area(a.centre).airports;
        for (const auto& t:towns_) if (t.city) area(t.centre).city=true;
        for (const auto& m:metro_.metros()) area(m.centre).districts.push_back(layoutAt(m.centre));
        for (const auto& p:plots_) if (retail(p)) area(p.centre).lots.push_back(&p);
        for (auto& [key,region]:regions) {
            const int quota=std::max(region.airports,region.city ? 2 : 1);
            // Any two-by-two group with a dealer in each town has all
            // four trades. Additional sites cycle through the same list.
            const auto first=unsigned(key.first)+2u*unsigned(key.second)+unsigned(rng::hash(seed(),0x5107));
            int n=0;
            const auto reserve=[&](const Plot& p,double gap) {
                if (place(p,gap,kinds[(first+n)%4])) ++n;
            };
            std::sort(region.lots.begin(),region.lots.end(),[&](const auto* a,const auto* b) {
                const auto rank=[&](const Plot& p) {
                    return std::tuple(rng::hash(seed(),p.seed,0x5107),p.centre.x,p.centre.y);
                };
                return rank(*a)<rank(*b);
            });
            for (double gap:{2400.,430.,325.}) for (const auto* p:region.lots) {
                if (n>=quota) break;
                reserve(*p,gap);
            }
            // Only pay for a streamed district when flat permanent lots
            // run out, e.g. in cities straddling a steep valley.
            for (auto c:region.districts) {
                if (n>=quota) break;
                const auto tile=layout(c);
                if (tile) for (const auto& p:tile->plots) {
                    if (n>=quota) break;
                    reserve(p,325.);
                }
            }
        }
        return;
    }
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
    const auto reserve=[&](const Plot& p,double separation) {
        return place(p,separation,kinds[showrooms_.size()%4]);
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
