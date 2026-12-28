#pragma once

#include "game_session.hpp"
#include "input.hpp"
#include "street_benchmark.hpp"

inline void startScene(Game& game,Camera& camera,const Options& opt,const std::optional<StreetBenchmark>& street,
                       bool ticketAct) {
    const bool playing=opt.play;
    if (playing && ticketAct && game.mainStation() >= 0) game.arrive(game.mainStation(), camera);
    else if (street) {
        float yaw = camera.yaw;
        const auto at = Play::onSidewalk(game.world.plan(), street->focus(), yaw);
        game.play.spawn(at, yaw);
    } else if (playing && opt.act == "watch") spawnWatcher(game.play,camera,opt);
    else if (playing && !(opt.mission >= 0 && game.begin(opt.mission)) &&
               !(opt.view == "default" && game.play.spawnStarter())) {
        glm::dvec2 at(camera.precisePosition().x, camera.precisePosition().z);
        float yaw = camera.yaw;
        if (opt.carAction() || opt.view == "default" || opt.view == "megacity") at = Play::onSidewalk(game.world.plan(), at, yaw);
        game.play.spawn(at, yaw);
    }
}

inline void liveControls(Game& game,const Options& opt,Camera& camera,float dt,float acted,bool& aimOn,
                         bool captured,glm::vec2 look) {
    auto& play=game.play;
    phys::PlayerInput in = game.lift.open() ? phys::PlayerInput{} : readPlayerInput(camera.yaw);
    scriptedWalk(opt, camera, in, acted);
    if (play.driving() || play.flying() || play.boating() || play.down()) aimOn = false;
    updateTrigger(play, camera, captured, aimOn, opt.act);
    if (opt.act == "shoot" && acted > 0.3f * float(play.shotsFired() + 1) && play.shotsFired() < 5) play.shootNearest();
    if (opt.act == "knock" && acted > 0.2f && !play.down() && acted < 1.0f)
        demoCarHit(play, camera.yaw);
    setDriveControls(play, opt);
    setFlightControls(play, opt);
    if (opt.act=="fly-replay" && acted>=16.f && play.armedAircraft() && play.shotsFired()==0)
        play.firePayload();
    play.update(in, look, dt, camera);
    game.updateMissions(dt, camera);
}

inline bool trainHere(const Play& play) {
    for (const Trains::Train& t : play.trains().trains())
        if (t.stopped >= 0 && glm::length(glm::vec2(play.trains().car(t, 4).pos.x, play.trains().car(t, 4).pos.z) -
                                          glm::vec2(play.focus().x, play.focus().z)) < 150.0f)
            return true;
    return false;
}
