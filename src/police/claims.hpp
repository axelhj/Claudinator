#pragma once

#include "fire.hpp"
#include "police/valuation.hpp"

namespace police {

inline Dollars Claim::increase(const fire::Structure* building) {
    const auto cost=property.cost(building);
    if (cost<=assessed) return 0;
    return cost-std::exchange(assessed,cost);
}

inline bool Claim::open(const fire::Structure* s) const {
    if (!s || s->stage==fire::Stage::Rubble) return false;
    if (!s->ruined()) return s->burning();
    return s->damage.levelled() || (s->damage.wallsGone() && s->stage==fire::Stage::Collapsed);
}

inline double development(const town::Plan& plan,glm::dvec2 p) {
    const auto district=plan.metro().district(p);
    if (district!=town::District::Rural && district!=town::District::Farmstead) return 0.;
    double distance=1000.;
    for (const auto& harbour:plan.harbours())
        distance=std::min(distance,glm::distance(p,harbour.shore)-harbour.halfWidth);
    for (const auto& h:plan.hoods())
        distance=std::min(distance,glm::distance(p,h.centre)-h.reach*.7);
    for (const auto& t:plan.towns())
        distance=std::min(distance,glm::distance(p,t.centre));
    return std::max(0.,distance);
}

struct Access {
    double road,centre;
    static Access at(const town::Plan& plan,glm::dvec2 p) {
        const double centre=development(plan,p);
        if (centre<=40.) return {0.,centre};
        double road=1200.;
        for (const auto& ref:plan.roadsNear(p-road,p+road).roads) {
            const auto& line=ref.road->pts;
            for (std::size_t k=1;k<line.size();++k) {
                road=std::min(road,town::segmentDistance(p,line[k-1],line[k]));
                if (road<=30.) return {road,centre};
            }
        }
        return {road,centre};
    }
};


class Claims {
    std::vector<Claim> pending_;
public:
    void clear() { pending_.clear(); }
    void restore(std::vector<Claim> costs) { pending_=std::move(costs); }
    const auto& pending() const { return pending_; }

    // Only keep the initial assessment for structures that are still changing.
    // The change counter avoids a district lookup for a missed shot.
    template<class Change>
    bool impact(const town::Plan& plan,fire::Scene& fires,grid::CellCoord cell,
                const gen::Placement& p,bool player,Change change) {
        const auto find=[&](const auto& a) { return a.region==plan.frame().id && a.cell==cell && a.seed==p.seed; };
        const auto revision=fires.revision();
        const auto centre=grid::cellOrigin(cell)+glm::dvec2(p.centre);
        const auto property=[&] { return Property::at(p,plan.metro().district(centre)); };
        const auto* old=fires.state(cell,p.seed);
        const auto before=old && player ? property().cost(old) : 0;
        const bool hit=change();
        if (revision==fires.revision()) return hit;
        if (!player) std::erase_if(pending_,find);
        else if (std::none_of(pending_.begin(),pending_.end(),find)) {
            pending_.push_back({cell,p.seed,{centre.x,p.base,centre.y},property(),before,
                                gen::policeFacility(p.facility),plan.frame().id});
        }
        return hit;
    }
    template<class Pay>
    void settle(unsigned region,const fire::Scene& fires,Pay pay) {
        std::erase_if(pending_,[&](Claim& c) {
            if (c.region!=region) return false;
            const auto* damage=fires.state(c.cell,c.seed);
            if (const auto delta=c.increase(damage)) pay(c,delta);
            return !c.open(damage);
        });
    }
};

}
