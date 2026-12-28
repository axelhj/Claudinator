#include "campaign.hpp"
#include "play.hpp"

namespace battle {

Campaign::Campaign(const town::Plan& plan) : sites_(locateAll(plan)) {
    if (sites_.empty()) return;
    worker_=std::make_unique<Workers>(1);
    // Separate the first attacks while keeping their smoke visible together.
    constexpr double offsets[kFronts]={0.,6.,13.,34.,25.};
    for (std::size_t i=0;i<sites_.size();++i)
        fields_.emplace_back(plan,sites_[i],worker_.get(),offsets[i]);
}

void Campaign::update(Play& play,glm::dvec3 eye,float seconds,bool playing) {
    auto& contacts=play.forces();
    contacts.begin();
    if (seconds>0.f) mapAt_.reset();
    jet_.reset();
    hardware_.clear();
    gunfire_.clear();
    if (worker_) worker_->setFocus({eye.x,eye.z});
    for (auto& f:fields_) {
        f.update(play,eye,seconds);
        if (playing && !inspecting_) {
            for (auto& p:f.soldiers_) contacts.add(p);
            for (auto& v:f.hardware_) if (glm::distance(v.at,eye)<415.) contacts.add(v);
        }
        const auto& vehicles=f.hardware();
        hardware_.insert(hardware_.end(),vehicles.begin(),vehicles.end());
        const auto& shots=f.gunfire();
        gunfire_.insert(gunfire_.end(),shots.begin(),shots.end());
        auto jet=f.jetPosition();
        if (jet && (!jet_ || glm::distance(*jet,eye)<glm::distance(*jet_,eye))) jet_=jet;
        if (inspecting_) break;
    }
    contacts.finish(play,playing ? std::clamp(seconds,0.f,.1f) : 0.f);
}

const std::vector<MapUnit>& Campaign::mapUnits(Point player) {
    // Panning a paused map does not move the observer or the units.
    if (mapAt_ && *mapAt_==player) return map_;
    map_.clear();
    bool ready=true;
    for (auto& f:fields_) ready &= f.mapUnits(player,map_);
    if (ready) mapAt_=player;
    return map_;
}

void Campaign::incoming(std::vector<weapons::Draw>& out,glm::dvec3 eye) const {
    for (const auto& f:fields_) f.incoming(out,eye);
}

void Campaign::drawPeople(const People& people,std::vector<int>& variants,std::vector<glm::dvec3>& feet,
                          std::vector<glm::mat4>& joints) const {
    for (const auto& f:fields_) f.drawPeople(people,variants,feet,joints);
}

void Campaign::drawPlanes(std::vector<AircraftDraw>& out) const {
    for (const auto& f:fields_) f.drawPlanes(out);
}

void Campaign::stage(Play& play,double seconds,bool all) {
    mapAt_.reset();
    for (auto& f:fields_) {
        f.stage(play,seconds);
        if (!all) break;
    }
}

void Campaign::inspection(bool troops) {
    inspecting_=true;
    if (!fields_.empty()) fields_.front().inspection(troops);
}

}
