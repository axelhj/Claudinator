#pragma once

#include "fire_view.hpp"
#include "options.hpp"

namespace views {
inline View battleView(View view,const Game& game,Game* stage=nullptr) {
    if (!game.battle.site()) return view;
    const auto& site=*game.battle.site();
    const auto name=std::string_view(view.name);
    const auto place=[](glm::dvec2 p,double h){ return glm::vec3(p.x,h,p.y); };
    if (name=="battle-horizon") {
        view.pos=place(site.centre+glm::dvec2(2100.,-4700.),670.);
        view.target=place(site.centre+glm::dvec2(-2900.,1250.),180.);
        view.fov=34.f;
        if (stage) {
            stage->battle.stage(stage->play,51.,true);
            stage->play.stageFire(32.,glm::dvec3(view.pos));
            stage->world.applyDamage(stage->play.fires().takeUpdates());
        }
        return view;
    }
    if (stage && (name=="battle-cover" || name=="battle-ladder" || name=="battle-dugout")) {
        stage->battle.stage(stage->play,0.);
        battle::Host order(site.opening.seed,site.opening.warmup);
        const auto& land=game.world.island();
        for (auto& w:order.works()) {
            if (!w.complete || !w.shelter) continue;
            const auto c=site.project(w.at,order.bases());
            stage->battle.update(stage->play,{c.x,land.ground(c),c.y},0.f,false);
            const auto* d=stage->battle.first().dugout(w.id);
            if (!d) continue;
            stage->world.applyDamage(stage->play.fires().takeUpdates());
            const auto position=[&](glm::vec3 local) {
                const auto p=d->world(local);
                return glm::vec3(p.x,p.y-land.ground({p.x,p.z}),p.z);
            };
            const bool room=name=="battle-dugout",shaft=name=="battle-ladder";
            view.pos=position(room ? glm::vec3(.2f,-2.99f,.34f) :
                              shaft ? glm::vec3(1.48f,.78f,-.89f) : glm::vec3(7.5f,6.1f,-8.4f));
            view.target=position(room ? glm::vec3(0,-3.44f,-4.32f) :
                                 shaft ? glm::vec3(0,-2.2f,0) : glm::vec3(0,-.8f,0));
            view.fov=room ? 77.f : 61.f;
            return view;
        }
    }
    if (stage && (name=="battle-transport" || name=="battle-losses")) {
        const bool lost=name=="battle-losses";
        stage->battle.stage(stage->play,lost ? 650. : 0.);
        auto aim=site.approach;
        stage->battle.update(stage->play,{aim.x,game.world.island().ground(aim),aim.y},0.f,false);
        if (lost) {
            stage->world.applyDamage(stage->play.fires().takeUpdates());
            for (auto& p:stage->battle.first().soldiers()) if (p.posture==battle::Posture::Fallen) {
                aim={p.at.x,p.at.z};
                view.pos=place(aim+glm::dvec2(4.,-3.),3.8);
                view.target=place(aim,.18);
                return view;
            }
        } else for (auto& m:stage->battle.hardware()) {
            if (m.kind!=MilitaryKind::Transport) continue;
            const glm::dvec2 f(std::sin(m.yaw),std::cos(m.yaw));
            aim={m.at.x,m.at.z};
            view.pos=place(aim-f*7.3,2.56);
            view.target=place(aim,2.21);
            view.fov=48.f;
            return view;
        }
    }
    if (name=="battle-troops" || name=="battle-motor") {
        const auto& field=game.world.plan().airfields()[site.fields[0]];
        const bool troops=name=="battle-troops";
        if (stage) stage->battle.inspection(troops);
        const double side=glm::dot(field.side,glm::dvec2(.45,.3))>0. ? 1. : -1.;
        view.pos=place(field.at(310.,side*(troops ? 8.7 : 21.)),troops ? 1.4 : 7.);
        view.target=place(field.at(310.,0.),troops ? 1. : 1.7);
        view.fov=troops ? 43.f : 49.f;
        return view;
    }
    const auto at=site.centre;
    const auto back=glm::normalize(site.approach-at);
    const auto right=glm::dvec2(back.y,-back.x);
    view.pos=place(at+back*67.+right*30.,49.);
    view.target=place(at,3.);
    view.fov=55.f;
    if (stage) {
        const bool hit=name=="battle-after";
        stage->battle.stage(stage->play,hit ? 51. : 0.);
        if (hit) {
            stage->play.stageFire(68.,{at.x,game.world.island().ground(at),at.y});
            stage->world.applyDamage(stage->play.fires().takeUpdates());
        }
    }
    return view;
}
}

// Keep regular pedestrian, mission, inspection and battle poses in one
// upload, with the camera-relative precision used by the rest of the town.
inline void drawCharacters(Game& game,Renderer& renderer,const Camera& camera,const Options& opt,
                           const views::View& view,float yaw,bool playing,float now,replay::Frame& draw) {
    auto& joints=draw.joints;
    auto& feet=draw.feet;
    auto& variants=draw.variants;
    collectCharacters(game,playing,opt.act=="watch",variants,feet,joints);
    if (opt.lineup)
        lineup(game.people,{view.target.x,game.world.island().ground({view.target.x,view.target.z}),view.target.z},
               yaw,opt.shot.empty() ? now : 0.f,variants,feet,joints,opt.view.starts_with("player-face"));
    renderer.setCharacters(variants,feet,joints,camera.precisePosition());
}
