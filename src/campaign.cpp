#include "campaign.hpp"
#include "play.hpp"
#include "rng.hpp"

#include <chrono>

namespace battle {

Campaign::Campaign(const town::Plan& plan) : Campaign(plan,locateAll(plan)) {}

Campaign::Campaign(const town::Plan& plan,std::vector<Site> sites) : sites_(std::move(sites)) {
    nextSeed_=unsigned(rng::hash(plan.seed(),0x7215));
    if (sites_.empty()) return;
    worker_=std::make_unique<Workers>(1);
    // Separate the first attacks while keeping their smoke visible together.
    constexpr double offsets[kFronts]={0.,6.,13.,34.,25.};
    for (std::size_t i=0;i<sites_.size();++i)
        fields_.push_back(std::make_unique<Field>(plan,sites_[i],worker_.get(),offsets[i%kFronts]));
}

void Campaign::update(Play& play,glm::dvec3 eye,float seconds,bool playing) {
    auto& contacts=play.forces();
    contacts.begin();
    if (seconds>0.f) {
        mapAt_.reset();
        miniAge_+=seconds;
        if (!inspecting_) turnover(play);
    }
    jet_.reset();
    hardware_.clear();
    gunfire_.clear();
    if (worker_) worker_->setFocus({eye.x,eye.z});
    for (auto& field:fields_) {
        auto& f=*field;
        if (f.retired_) continue;
        f.update(play,eye,seconds);
        if (playing && !inspecting_) {
            for (auto& p:f.soldiers_) contacts.add(p);
            for (const auto& jet:f.planes_)
                contacts.addJet(jet.key,jet.draw.origin,jet.heading);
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
    for (auto& f:fields_) if (!f->retired_) ready &= f->mapUnits(player,map_);
    miniAt_=player;
    miniAge_=ready ? 0.f : 1.f;
    if (ready) mapAt_=player;
    return map_;
}

const std::vector<MapUnit>& Campaign::miniUnits(Point player) {
    // Use the same positions and live roster as M. Update the expensive
    // building avoidance at 10 Hz while rotating the HUD every frame.
    if (miniAge_>=.1f || glm::distance(player,miniAt_)>100.) return mapUnits(player);
    return map_;
}

void Field::retire(Play& play) {
    if (!retired_) {
        retired_=true;
        play.forces().retire(site_->opening.seed);
        soldiers_.clear();
        hardware_.clear();
        planes_.clear();
        fallen_.clear();
        wrecks_.clear();
        gunfire_.clear();
        jet_.reset();
    }
    // Never close up a trench under a player or during a ladder crossing.
    std::erase_if(dugouts_,[&](const auto& entry) {
        const auto& d=entry.second;
        if (play.inTrench(d) || play.climbing(d.key)) return false;
        play.excavate(d,false,false);
        return true;
    });
}

void Campaign::turnover(Play& play) {
    bool changed=false;
    if (next_.valid() && next_.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
        fields_[replacing_]=next_.get();
        changed=true;
    }
    for (std::size_t i=0;i<fields_.size();++i) {
        auto& f=*fields_[i];
        if (!f.retired_ && !f.view_.ended()) continue;
        if (!f.retired_) changed=true;
        f.retire(play);
        if (next_.valid() || !f.dugouts_.empty()) continue;

        // Reserve the high key bits for wrecks and parapets. Cycle through
        // new seeds outside the range occupied by the five opening scenarios.
        const int seed=256+int(nextSeed_++%(16384-256));
        std::vector<Site> all;
        for (auto& field:fields_) all.push_back(*field->site_);
        replacing_=i;
        next_=std::async(std::launch::async,[&plan=f.plan_,all=std::move(all),i,seed,worker=worker_.get()] {
            auto site=relocate(plan,all,i,seed);
            // Find an actual opening engagement in the new simulation.
            // Keep the turn live so its shots are delivered exactly once.
            auto host=std::make_unique<Host>(seed,0);
            auto origin=(host->bases()[0]+host->bases()[1])*.5;
            for (int step=0;step<1100 && !host->ended();++step) {
                const auto& shots=host->incoming();
                const auto target=std::find_if(shots.begin(),shots.end(),[&](const Event& e) {
                    const auto& bases=host->bases();
                    return e.heavy && e.at.x>bases[0].x+10. && e.at.x<bases[1].x-10.;
                });
                if (target!=shots.end()) { origin=target->at; break; }
                host->advance(host->untilImpact());
            }
            if (host->ended()) host=std::make_unique<Host>(seed,0);
            site.opening={seed,host->turn()-1,host->turn(),origin};
            auto fresh=std::make_unique<Field>(plan,site,worker,0.);
            fresh->walls_=Field::streets(plan,site);
            fresh->view_=*host;
            fresh->sim_=std::move(host);
            return fresh;
        });
    }
    if (changed) {
        sites_.clear();
        for (auto& f:fields_) if (!f->retired_) sites_.push_back(*f->site_);
        miniAge_=1.f;
    }
}

void Campaign::incoming(std::vector<weapons::Draw>& out,glm::dvec3 eye) const {
    for (const auto& f:fields_) if (!f->retired_) f->incoming(out,eye);
}

void Campaign::drawPeople(const People& people,std::vector<int>& variants,std::vector<glm::dvec3>& feet,
                          std::vector<glm::mat4>& joints) const {
    for (const auto& f:fields_) if (!f->retired_) f->drawPeople(people,variants,feet,joints);
}

void Campaign::drawPlanes(std::vector<AircraftDraw>& out) const {
    for (const auto& f:fields_) if (!f->retired_) f->drawPlanes(out);
}

void Campaign::stage(Play& play,double seconds,bool all) {
    mapAt_.reset();
    miniAge_=1.f;
    for (auto& f:fields_) {
        f->stage(play,seconds);
        if (!all) break;
    }
}

void Campaign::inspection(bool troops) {
    inspecting_=true;
    if (!fields_.empty()) fields_.front()->inspection(troops);
}

}
