#pragma once

#include "game_session.hpp"
#include "map_script.hpp"
#include "input.hpp"
#include "overlay.hpp"
#include "police/study.hpp"
#include "street_benchmark.hpp"

inline const town::abandoned::Field* hangarDemo(const town::Plan& plan) {
    const auto fields=town::abandoned::sites(plan);
    if (fields.empty()) return nullptr;
    return &*std::min_element(fields.begin(),fields.end(),[&](const auto& a,const auto& b) {
        return glm::distance(a.centre,plan.startCentre())<glm::distance(b.centre,plan.startCentre());
    });
}

inline void startScene(Game& game,Camera& camera,const Options& opt,const std::optional<StreetBenchmark>& street,
                       bool ticketAct) {
    const bool playing=opt.play;
    if (playing && !opt.shot.empty() &&
        (opt.view=="abandoned-bay" || (opt.view=="abandoned-hangar" && opt.act.starts_with("fly")))) {
        if (const auto* f=hangarDemo(game.world.plan()))
            return game.play.spawn(f->at(f->bay+f->halfDepth+4.,1.85),opt.view=="abandoned-bay" ? -f->yaw() : f->yaw());
    }
    if (playing && opt.act=="damages" && !opt.shot.empty()) {
        if (const auto* site=police::nearestHQ(game.world.plan())) {
            const auto pad=site->pad(0);
            const auto side=site->right();
            return game.play.spawn(glm::dvec2(pad.x,pad.z)+side*3.3,float(std::atan2(-side.x,side.y)));
        }
    }
    if (playing && opt.act=="shop" && (game.visit=weapons::shop::sample(game.world.plan()))) {
        const auto q=game.visit->approach();
        const auto f=game.visit->site.front;
        return game.play.spawn({q.x,q.z},std::atan2(f.x,-f.y));
    }
    if (playing && ticketAct && opt.view=="air-tickets") game.arrive(0,camera,true);
    else if (playing && ticketAct && opt.view=="local-platform" && !game.world.plan().localRail().stations.empty()) {
        const auto& plan=game.world.plan();
        game.arrive(int(plan.railway().stations.size()+plan.localRail().stations.size()/2),camera);
    }
    else if (playing && ticketAct && game.mainStation() >= 0) game.arrive(game.mainStation(), camera);
    else if (street) {
        float yaw = camera.yaw;
        const auto at = Play::onSidewalk(game.world.plan(), street->focus(), yaw);
        game.play.spawn(at, yaw);
    } else if (playing && opt.act=="swim") {
        const auto& land=game.world.plan().island();
        const auto out=land.beachDir();
        const auto home=glm::dvec2(camera.pos.x,camera.pos.z);
        for (int metres=0;metres<=4000;++metres) {
            const auto p=home+out*double(metres);
            if (land.shore(p)<0. && land.ground(p)<-2.5)
                return game.play.spawn(p,float(std::atan2(-out.x,out.y)));
        }
        game.play.spawn(home,camera.yaw);
    } else if (playing && opt.act == "watch") spawnWatcher(game.play,camera,opt);
    else if (playing && !(opt.mission >= 0 && game.begin(opt.mission)) &&
               !(opt.view == "default" && game.play.spawnStarter())) {
        glm::dvec2 at(camera.precisePosition().x, camera.precisePosition().z);
        float yaw = camera.yaw;
        if (opt.carAction() || opt.view == "default" || opt.view == "megacity") at = Play::onSidewalk(game.world.plan(), at, yaw);
        if (opt.view=="police-garage" && opt.act.starts_with("patrol"))
            at-=glm::dvec2(camera.right().x,camera.right().z)*3.2;
        game.play.spawn(at, yaw);
    }
}

inline void liveControls(Game& game,const Options& opt,Camera& camera,float dt,float acted,bool& aimOn,
                         bool captured,glm::vec2 look) {
    auto& play=game.play;
    if (!opt.shot.empty() && !opt.review && (opt.act=="fly" || opt.act=="fly-cockpit") &&
        acted>=30.f && play.flying()) return;
    const bool study=!opt.shot.empty() && opt.act.starts_with("patrol");
    if (study && play.settled() && !play.deaths()) {
        if (!play.policeRecord().wanted().level)
            play.stagePatrol(police::studyLevel(opt.act));
        if (play.pursued() && acted>police::studySeconds(opt.act)) {
            if (opt.act=="patrol-map" && !game.map.open()) game.map.toggle(game.at(),300.);
            if (opt.view=="police-garage" && opt.act=="patrol" && acted<25.f) {
                if (police::leavingGarage(play,game.world.plan(),&camera)) return;
            } else if (police::studyCamera(play,camera,opt.act)) return;
        }
    }
    phys::PlayerInput in = game.lift.open() ? phys::PlayerInput{} : readPlayerInput(camera.yaw,play.descent().active());
    scriptedWalk(opt, camera, in, acted);
    if (!opt.shot.empty() && opt.view=="abandoned-hangar" && opt.act.starts_with("fly") && !play.flying()) {
        if (const auto* f=hangarDemo(game.world.plan())) in.move=-glm::vec2(f->along);
    }
    if (game.visit && play.settled() && game.visit->walk(play.travelPosition(),in)) game.shop.show(play);
    if (opt.act=="swim") {
        const auto n=game.world.plan().island().beachDir();
        in.move=glm::vec2(n.y,-n.x);
        in.sprint=true;
    }
    const bool canopy=opt.act=="parachute" || opt.act=="chute-dive";
    if (canopy || opt.act=="freefall" || opt.act=="tuck") {
        const auto& descent=play.descent();
        if (descent.active()) {
            if (canopy && descent.elapsed>=2.f && descent.phase==phys::Descent::Phase::Falling)
                game.interact();
            if (opt.act=="tuck" || (opt.act=="chute-dive" && descent.fill==1.f))
                in.move=phys::descentArrows(false,false,true,false);
            else if (descent.fill==1.f) in.move.x=.64f;
        } else if (play.flying() && play.controllable() && play.plane()->altitude()>100.f) {
            game.interact();
        } else if (!play.flying() && play.settled() && play.toggleCar() && play.flying()) {
            play.teleport(game.at(),camera);
        }
    }
    if (!play.onFoot()) aimOn = false;
    updateTrigger(play, camera, captured, aimOn, opt.act);
    if (opt.act=="damages" && !opt.shot.empty() && acted>.4f && !play.shotsFired()) {
        if (const auto* site=police::nearestHQ(game.world.plan())) {
            Camera aim;
            aim.place(play.travelPosition()+glm::dvec3(0,1.4,0));
            aim.lookAt(site->pad(0)+glm::dvec3(0,1.4,0));
            play.setAiming(true);
            play.shoot(aim);
        }
    }
    if (opt.act=="flare" && play.onFoot()) {
        if (play.inventory().selected()!=weapons::Id::Flare) play.selectWeapon(1);
        play.setAiming(true);
        look.y=(camera.pitch-1.11f)/FollowCamera::kSensitivity;
        if (acted>.72f && !play.shotsFired()) play.shoot(camera);
    }
    if (opt.act == "shoot" && acted > 0.3f * float(play.shotsFired() + 1) && play.shotsFired() < 5) play.shootNearest();
    if (opt.act == "knock" && acted > 0.2f && !play.down() && acted < 1.0f)
        demoCarHit(play, camera.yaw);
    setDriveControls(play, opt);
    if (opt.act=="fly-hold" && !play.flying() && play.settled() &&
        play.toggleCar() && play.flying()) play.teleport(game.at(),camera);
    // The parked fighter faces across the runway. Start scripted rolls
    // on its centreline, with a full runway ahead of the aircraft.
    if (!opt.shot.empty() && opt.view=="pilot" && opt.act.starts_with("fly") && opt.act!="fly-hold" &&
        !play.flying() && play.settled() && play.toggleCar() && play.armedAircraft()) {
        for (const auto& a:game.world.plan().airfields()) {
            if (!a.military || !a.covers(game.at(),5.)) continue;
            const auto start=a.at(gen::hangarOf(a).u,0.);
            play.world().relocate(play.plane()->id(),{start.x,a.height+gen::kApronLift+.05,start.y},
                                  float(std::atan2(a.along.x,a.along.y)),{});
            break;
        }
    }
    setFlightControls(play, opt);
    if (opt.act=="fly-replay" && acted>=16.f && play.armedAircraft() && play.shotsFired()==0)
        play.firePayload();
    play.update(in, look, dt, camera);
    game.updateMissions(dt, camera);
}

inline bool captureAction(const Options& opt,const Play& play,bool settled) {
    if (opt.act=="fly-hold" && play.plane() && !play.plane()->heli())
        return play.plane()->flightHold() && std::abs(play.plane()->velocity().y)<.12f &&
               std::abs(play.plane()->body(1.f)[0].y)<.008f;
    if (opt.act=="fly-hover" && play.plane() && play.plane()->heli())
        return play.plane()->flightHold() && glm::length(play.plane()->velocity())<.2f;
    if (opt.act=="flare") return std::any_of(play.particles().begin(),play.particles().end(),
        [](const fx::Particle& p){return p.kind==fx::Kind::Signal && p.phase>=1.15f;});
    if (opt.act=="parachute") return play.descent().elapsed>4.5f;
    if (opt.act=="tuck") return play.descent().elapsed>3.5f;
    if (opt.act=="chute-dive") return play.descent().canopyDive()>.99f;
    if (opt.act=="freefall") return play.descent().elapsed>1.8f;
    return settled;
}

inline bool trainHere(const Play& play) {
    for (const Trains::Train& t : play.trains().trains())
        if (t.line<0 && t.stopped >= 0 && glm::length(glm::vec2(play.trains().car(t, 4).pos.x, play.trains().car(t, 4).pos.z) -
                                          glm::vec2(play.focus().x, play.focus().z)) < 150.0f)
            return true;
    return false;
}

inline const char* holdMessage(Play& play) {
    const auto* aircraft=play.plane();
    const bool wasOn=aircraft->flightHold();
    const bool enabled=play.toggleFlightHold();
    if (aircraft->heli()) return enabled ? "Helicopter   Flight hold" : "Helicopter   Manual";
    if (enabled) return "Autopilot   Heading, altitude and speed";
    if (wasOn) return "Manual flight";
    return aircraft->onGround() ? "Autopilot   Airborne only" : "Autopilot   Level out and gain speed";
}

inline float advanceCapture(Game& game,const Options& opt,bool playing,bool ready,MapScript& mapScript,
                            float acted,float dt,float rode,long& settled) {
    auto& play=game.play;
    const bool seated = !opt.carAction() || play.driving() || play.boating();
    acted = playing && seated && (play.settled() || play.flying()) ? acted + dt : 0.f;
    mapScript.update(game, opt, acted);
    const bool staged=!opt.act.starts_with("patrol") || (acted>police::studySeconds(opt.act)+.1f &&
                      play.pursued() && (opt.act!="patrol-foot" || police::outOfCar(play)) &&
                      (opt.view!="police-garage" || opt.act!="patrol" || acted>=25.f ||
                       police::leavingGarage(play,game.world.plan())));
    if (opt.profileBlasts && settled>=30) ready=true; // Include frames waiting for replacement meshes.
    settled = staged && (opt.act!="shop" || game.shop.open()) && ready && (!playing || play.settled() || play.flying()) &&
                      (opt.act.empty() || acted > (opt.act == "watch" ? 25.0f : opt.act=="fly-replay" ? 45.f : opt.act.starts_with("fly") ? 30.0f : opt.act == "boat" ? 9.0f : 2.0f)) &&
                      (opt.act != "train" || rode > 25.0f) && (opt.act != "boat" || play.boating()) && (opt.act != "enter" || play.insideBuilding()) &&
                      (!opt.act.starts_with("fly") || play.flying())
                  ? settled + 1 : 0;
    return acted;
}

inline void drawPlayOverlay(Game& game,Camera& camera,TicketMenu& tickets,bool playing,bool spectator) {
    auto& play=game.play;
    if (playing && play.aiming()) drawCrosshair();
    if (playing || spectator) game.overlay(camera,!playing);
    if (!playing || game.map.open()) return;
    if (play.atLadder()) ImGui::GetForegroundDrawList()->AddText({24,122},IM_COL32_WHITE,"F   Climb ladder");
    if (!game.shop.open()) tickets.draw(play.atTicketMachine(),play.atAirTicket());
}
