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
                           const views::View& view,float yaw,bool playing,float now) {
    std::vector<glm::mat4> joints;
    std::vector<glm::dvec3> feet;
    std::vector<int> variants;
    collectCharacters(game,playing,opt.act=="watch",variants,feet,joints);
    if (opt.lineup)
        lineup(game.people,{view.target.x,game.world.island().ground({view.target.x,view.target.z}),view.target.z},
               yaw,opt.shot.empty() ? now : 0.f,variants,feet,joints,opt.view.starts_with("player-face"));
    renderer.setCharacters(variants,feet,joints,camera.precisePosition());
}
