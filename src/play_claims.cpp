#include "play.hpp"
#include "gen/craters.hpp"
#include "police/claims.hpp"

bool Play::strikeFacade(grid::CellCoord cell,const gen::Placement& p,glm::dvec3 point) {
    return duty_.claims.impact(plan_,fires_,cell,p,true,[&] {
        return weapons::breachCladding(fires_,cell,p,point);
    });
}

void Play::settleClaims() {
    duty_.claims.settle(plan_.frame().id,fires_,[this](const police::Claim& c,police::Dollars loss) {
        if (!player_ || spawnPending_ || health_<=0.f) duty_.record.lifetimeLoss(loss);
        else offence(c.centre,loss,0,c.automatic);
    });
}

void Play::playerFlame(glm::dvec3 start,glm::dvec3 end,double radius) {
    const auto first=fires_.embers().size();
    fires_.flame(start,end,radius);
    if (fires_.embers().size()==first) return;
    const auto at=fires_.embers()[first].tree.at();
    const auto access=police::Access::at(plan_,{at.x,at.z});
    police::Dollars price=0;
    for (auto k=first;k<fires_.embers().size();++k) {
        const auto& tree=fires_.embers()[k].tree;
        price+=police::treeCost(tree.trunk,access.road,access.centre);
    }
    offence(at,price);
}

void Play::assessCrater(glm::dvec2 at,double height,const std::vector<fire::Tree>& trees,bool newMark) {
    police::Dollars price=0;
    if (!trees.empty()) {
        const auto access=police::Access::at(plan_,at);
        for (const auto& t:trees) price+=police::treeCost(t.trunk,access.road,access.centre);
    }
    if (newMark) price+=police::kRoad*gen::pavingHit(plan_,at).sections;
    if (price) offence({at.x,height,at.y},price);
}
