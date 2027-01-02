#include "play.hpp"
#include "police/claims.hpp"
#include "gen/craters.hpp"
#include "precinct_flight.hpp"

void Play::inheritInventory(const Play& from) {
    inventory_=from.inventory_;
    last_=from.last_;
    last_.body={};
    last_.berth=~std::size_t{};
    time_=from.time_;
    steps_=from.steps_;
    duty_.restore(from.duty_.snapshot(),plan_.frame());
}

void Play::offence(glm::dvec3 where,police::Dollars loss,police::Dollars disturbance,bool automatic) {
    if (!player_ || spawnPending_ || health_<=0.f) return;
    const auto world=plan_.frame().toWorld({where.x,where.z});
    std::uint64_t witness=0;
    if (!automatic) {
        if (interior_) witness=residents_.witness(where,police::kSpot);
        if (!witness && crowd_) witness=crowd_->witness(where,police::kSpot);
        if (!witness && !interior_) witness=residents_.witness(where,police::kSpot);
    }
    duty_.record.offence(world,loss,std::max(loss,disturbance),witness,automatic);
}

bool Play::strikeResident(JPH::BodyID body,bool player) {
    const auto injury=residents_.hit(body);
    if (injury) residentInjury(*injury,player);
    return injury.has_value();
}

void Play::residentInjury(const Residents::Injury& injury,bool player) {
    duty_.record.incapacitated(injury.id);
    if (player) offence(injury.at,0,5000,injury.officer);
}

bool Play::patrolParked(const town::Precinct& site,int pad) const {
    if (!site.headquarters || pad<0 || pad>1) return false;
    const auto* damage=fires_.state(site.cell(),site.seed);
    return (!damage || !damage->ruined()) && duty_.hangar.available({site.seed,pad},duty_.record.history().clock);
}

void Play::patrolAircraft(glm::dvec3 eye,std::vector<AircraftDraw>& out) const {
    patrols_.aircraft(out);
    town::parkedPatrols(plan_,eye,out,[this](const auto& site,int pad) { return patrolParked(site,pad); });
}

void Play::planes(std::vector<AircraftDraw>& out) const {
    planes_.draws(world_.alpha(),out,carCam_.view==CarCamera::View::FirstPerson);
    patrolAircraft(focus_,out);
}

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
