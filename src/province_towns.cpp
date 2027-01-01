#include "province_towns.hpp"
#include "planning_batch.hpp"

#include <memory>

#include "plan.hpp"
#include "province_blocks.hpp"
#include "province_districts.hpp"

#include <algorithm>
#include <cmath>

namespace town::province {
namespace {

struct Network {
    const Plan& plan;
    RoadNet& net;
    std::vector<Neighbourhood>& hoods;
    std::vector<Town>& towns;
    std::vector<Plot>& plots;

    Town& assign(Settlement& s,Point at,Point gate) {
        s.centre=at;
        s.anchor=gate;
        s.town=int(towns.size());
        auto& t=towns.emplace_back();
        t.centre=at;
        t.population=s.population;
        t.continental=true;
        t.firstHood=int(hoods.size());
        return t;
    }

    // A village belongs to the single layout tile that will build its
    // houses and side streets. Keep the centre far enough inside the tile
    // for the longest lane and terminate the public road at its entrance.
    bool villageAt(Settlement& s,Point spot,double reach) {
        const auto tile=layoutCentre(layoutAt(s.centre));
        const auto room=kLayoutSize*.5-(reach*1.65+72.);
        const auto start=glm::clamp(spot,tile-room,tile+room);
        const Centre survey(plan,s);
        for (auto offset:{Point(0.),Point(105.,50.),Point(-105.,-50.),Point(0.,120.),Point(0.,-120.)}) {
            const auto at=glm::clamp(start+offset,tile-room,tile+room);
            if (plan.island().shore(at)<160. || plan.waterReserved(at,55.) ||
                plan.onAirfield(at,340.) || slopeAt(plan.island(),at)>.141) continue;
            for (double hand:{1.,-1.}) {
                const Point dx(hand,0.);
                const auto entry=at+dx*(reach+14.),gate=entry+dx*72.;
                if (!survey.planStreet(at,gate)) continue;
                auto& t=assign(s,at,gate);
                t.village=true;
                t.hoods=1;
                t.villageEntry=entry;
                auto& h=hoods.emplace_back();
                h.centre=at;
                h.reach=reach;
                h.town=s.town;
                h.village=true;
                h.angle=Rng(s.id).uniform(-.16f,.16f);
                h.density=.96f;
                h.districtGroup=std::uint8_t(128+(s.id&127));
                auto& r=net.roads.emplace_back(RoadKind::Collector,6.6,1.55,-1,false,
                                                std::vector<Point>{entry,gate},0,s.town);
                r.continental=true;
                return true;
            }
        }
        return false;
    }

    bool village(Settlement& s) {
        const double reach=std::clamp(73.+3.25*std::sqrt(double(s.population)),87.,226.);
        if (villageAt(s,s.centre,reach)) return true;
        const auto room=std::min(reach,104.);
        for (auto offset:{Point(0.),Point(370.,0.),Point(-370.,0.),Point(0.,370.),Point(0.,-370.)})
            if (villageAt(s,s.centre+offset,room)) return true;
        return false;
    }

    struct Market {
        Centre survey;
        Point at;
        std::vector<Plot> frontages;
    };

    std::unique_ptr<Market> prepare(const Settlement& s) const {
        constexpr Point offsets[]={{0.,0.},{0.,230.},{180.,-75.},{-225.,-120.},{35.,-265.},
            {425.,245.},{-470.,240.},{235.,-407.},{-445.,-351.},{0.,750.},{0.,-750.}};
        for (const Point offset:offsets) {
            const auto at=s.centre+offset;
            if (plan.island().shore(at)<245. || plan.waterReserved(at,112.) || plan.onAirfield(at,640.)) continue;
            Centre survey(plan,s);
            if (!survey.grow(at)) continue;
            auto frontages=buildPlots(plan.island(),survey.hoods,survey.links,false,survey.mergedLots);
            if (std::none_of(frontages.begin(),frontages.end(),[](const auto& p){return p.square;})) continue;
            survey.workplaces.allocate(frontages,plan,survey.links);
            return std::make_unique<Market>(Market{std::move(survey),at,std::move(frontages)});
        }
        return {};
    }

    void publish(Settlement& s,Market& market) {
        auto& survey=market.survey;
        auto& t=assign(s,market.at,survey.gate);
        t.city=s.population>=60000;
        t.hoods=int(survey.hoods.size())-1;
        const int shift=t.firstHood-1;
        for (std::size_t k=1;k<survey.hoods.size();++k) {
            auto& h=survey.hoods[k];
            h.town=s.town;
            hoods.push_back(h);
        }
        for (auto& r:survey.links.roads) {
            if (r.hood>0) r.hood+=shift;
            r.continental=true;
            r.town=s.town;
            net.roads.push_back(std::move(r));
        }
        for (auto sq:survey.links.squares) {
            sq.hood+=shift;
            net.squares.push_back(sq);
        }
        for (auto& p:market.frontages) {
            if (p.hood<1) continue;
            p.hood+=shift;
            p.seed=rng::hash(s.id,p.seed);
            plots.push_back(p);
        }
    }
};

}

void buildTowns(const Plan& plan,std::span<Sketch> regions,MetroLayout& metro,RoadNet& net,
                std::vector<Neighbourhood>& hoods,std::vector<Town>& towns,std::vector<Plot>& plots) {
    struct Address {
        Sketch* area;
        Settlement* place;
    };
    std::vector<Address> sites;
    for (auto& area:regions) for (auto& s:area.settlements) {
        s.town=-1;
        s.anchor=s.centre;
        sites.push_back({&area,&s});
    }
    std::sort(sites.begin(),sites.end(),[](auto a,auto b) {
        const auto& p=*a.place;
        const auto& q=*b.place;
        if (p.population!=q.population) return p.population>q.population;
        if (p.id!=q.id) return p.id<q.id;
        return p.centre.x!=q.centre.x ? p.centre.x<q.centre.x : p.centre.y<q.centre.y;
    });
    Network network{plan,net,hoods,towns,plots};
    // Plot allocation only reads a settlement and the regional terrain.
    // Assign global town and neighbourhood IDs in population order after
    // all parallel work, so skipped markets consume no IDs.
    const auto count=std::count_if(sites.begin(),sites.end(),[](auto p){return p.place->population>=3000;});
    std::vector<std::unique_ptr<Network::Market>> markets(count);
    planBatch<2,1>(markets.size(),[&](std::size_t i) { markets[i]=network.prepare(*sites[i].place); });
    for (std::size_t i=0;i<sites.size();++i) {
        auto& s=*sites[i].place;
        if (i>=markets.size()) network.village(s);
        else if (markets[i]) network.publish(s,*markets[i]);
    }
    ProvinceDistricts districts{plan,metro,net};
    for (const auto& [area,s]:sites) districts.add(*s,area->settlements);
}

}
