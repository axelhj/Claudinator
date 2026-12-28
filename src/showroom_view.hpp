#pragma once
#include "game.hpp"
#include "views.hpp"

namespace views {

inline View showroomView(View v,const town::Plan& plan,Game* stage) {
    const std::string_view name=v.name;
    const bool classic=name=="showroom-classic", fire=name=="showroom-fire";
    for (const auto& shop:plan.showrooms()) {
        if (shop.kind!=(classic ? town::Showroom::Classics : town::Showroom::Combined)) continue;
        const auto position=[&](double x,double y,double z) {
            const auto at=shop.door()+glm::dvec2(shop.front.y,-shop.front.x)*x+shop.front*z;
            return glm::dvec3(at.x,shop.base+y,at.y);
        };
        const auto pose=[&](double x,double y,double z) {
            auto at=position(x,y,z);
            at.y-=plan.island().ground({at.x,at.z});
            return glm::vec3(at);
        };
        if (name=="showroom") {
            v.pos=pose(3.1,2.1,10.6);
            v.target=pose(0,2.46,0);
        } else {
            v.pos=classic ? pose(-.14,1.31,-.85) : pose(-6.9,1.61,-.87);
            v.target=classic ? pose(-2.56,.84,-4.8) : pose(-.3,1.04,-5.);
        }
        if (fire && stage) {
            auto& fires=stage->play.fires();
            for (const auto& b:gen::planCell(plan,shop.cell())) if (b.dealership() && !fires.state(shop.cell(),b.seed)) {
                fires.light(b,shop.cell(),position(0,1.6,-4.));
                stage->play.stageFire(74.,position(-6.9,1.61,-.87));
                stage->world.applyDamage(fires.takeUpdates());
            }
        }
        break;
    }
    return v;
}

}
