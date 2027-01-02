#pragma once

#include "game.hpp"
#include "gen/vegetation.hpp"
#include "views.hpp"

namespace views {

inline View groveView(View view,const town::Plan& plan,Game* stage) {
    const std::string_view name=view.name;
    const bool close=name.starts_with("fire-stump");
    const auto cell=grid::cellAt(-48127.1,-5244.);
    auto data=gen::cellColliders(plan,cell);
    if (data.trees.empty()) return view;
    fire::Tree tree{};
    glm::dvec3 eye{};
    double best=-1.e6;
    const auto origin=grid::cellOrigin(cell);
    for (const auto& candidate:data.trees) {
        const fire::Tree root{cell,candidate};
        const auto at=root.at();
        const double range=close ? std::max(1.7,.67*candidate.height) : std::clamp(candidate.tip()*1.34,12.,24.);
        for (int i=0;i<8;++i) {
            const auto back=glm::dvec3(std::sin(i*.7854),0,std::cos(i*.7854));
            const auto camera=at+back*range;
            const auto local=glm::dvec2(camera.x,camera.z)-origin;
            if (std::min({local.x,local.y,256.-local.x,256.-local.y})<13.) continue;
            const double ground=plan.island().ground({camera.x,camera.z});
            double score=-std::abs(ground-at.y)+(close ? 18.*candidate.radius : -.45*std::abs(12.-candidate.tip()));
            for (const auto& other:data.trees) {
                if (other.base==candidate.base) continue;
                auto delta=glm::dvec3(other.base-candidate.base);
                if (!close && glm::length(delta)<candidate.crown+other.crown+2.) score+=5.;
                delta.y=0.;
                const auto t=glm::dot(delta,back);
                const double r=glm::length(delta-back*glm::clamp(t,0.,range));
                if (close) {
                    if (t>0. && r<other.crown+.85) score-=95.;
                    continue;
                }
                if (t>1. && r<other.crown*1.93+1.5) score-=95.;
                if (glm::length(delta-back*range)<std::max(7.,2.2*other.crown)) score-=500.;
            }
            if (score>best) {
                tree=root;
                eye=camera;
                best=score;
            }
        }
    }
    if (best<=-1.e6) return view;
    const auto at=tree.at();
    if (name.starts_with("canopy-")) {
        const auto axis=name=="canopy-sun" ?
            glm::dvec3(.45,.8,.3) : glm::dvec3(-.25,1.,-.12);
        const auto aim=at+glm::dvec3(0,tree.trunk.tip()*.68,0);
        const auto from=aim-axis*((aim.y-at.y-1.7)/axis.y);
        view.pos={float(from.x),1.7f,float(from.z)};
        view.target={float(aim.x),float(aim.y-plan.island().ground({aim.x,aim.z})),float(aim.z)};
        return view;
    }
    view.pos={float(eye.x),4.6f,float(eye.z)};
    view.target={float(at.x),tree.trunk.tip()*.4f,float(at.z)};
    if (close) {
        view.pos.y=float(at.y+tree.trunk.height*1.38-plan.island().ground({eye.x,eye.z}));
        view.target.y=tree.trunk.height*.83f;
        view.fov=39.f;
    }
    if (stage) {
        auto& fires=stage->play.fires();
        if (close) fires.load(cell,{tree.trunk});
        else fires.load(cell,std::move(data.trees));
        fires.light(tree);
        const int days=name=="fire-stump-cold" ? 4 : name=="fire-stump-ash" ? 1 : 0;
        stage->play.stageFire(name=="fire-grove" ? 16. : fire::kSnagAge+22.+days*dayclock::kCycle,at);
        stage->world.applyDamage(fires.takeUpdates());
    }
    return view;
}

inline View fireView(View v,const town::Plan& plan,Game* stage=nullptr) {
    const std::string_view name=v.name;
    if (name=="fire-bush" || name=="fire-bush-after") {
        const auto centre=plan.startCentre();
        const auto home=grid::cellAt(centre.x,centre.y);
        for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
            const grid::CellCoord cell{home.x+i,home.z+j};
            auto roots=gen::fireRoots(gen::collisionPlants(plan,cell));
            for (const auto& root:roots) {
                if (!root.shrub() || root.tip()<1.1f) continue;
                const auto at=fire::Tree{cell,root}.at();
                const glm::dvec2 eye(at.x+3.1,at.z+3.6);
                if (std::abs(plan.island().ground(eye)-at.y)>.3) continue;
                if (stage) {
                    auto& fires=stage->play.fires();
                    fires.load(cell,std::move(roots));
                    fires.heat(at,.35);
                    stage->play.stageFire(name=="fire-bush" ? 3. : 245.,at);
                    stage->world.applyDamage(fires.takeUpdates());
                }
                return {v.name,{eye.x,1.66,eye.y},{at.x,.67,at.z},v.fov};
            }
        }
        return v;
    }
    if (name=="fire-crater") {
        const glm::dvec2 at(-32000.,40512.);
        const auto h=plan.island().ground(at);
        const glm::dvec3 hit(at.x,h,at.y);
        if (stage && stage->play.detonations().empty()) {
            stage->play.bombBurst(hit,{0,-1,0});
            stage->play.stageFire(130.,hit);
            stage->world.applyDamage(stage->play.fires().takeUpdates());
        }
        const auto eye=at+glm::dvec2(7.,11.);
        return {v.name,{eye.x,h+8.-plan.island().ground(eye),eye.y},{at.x,-.4,at.y},59.f};
    }
    if (name=="fire-grove" || name=="fire-snag" || name.starts_with("fire-stump")) return groveView(v,plan,stage);
    const bool study=name.starts_with("fire-dust-");
    const bool street=name=="fire-street" || name=="fire-wall" || name=="fire-dust" || study;
    const bool roof=name=="fire-roof-before" || name=="fire-roof-after";
    const bool high=roof || name=="fire-vented" || name=="fire-highrise" || name=="fire-highrise-after" || name=="fire-deck" || street;
    const bool industrial=name=="fire-steel";
    const bool breach=name=="fire-glass" || name=="fire-bank" || industrial;
    const bool office=name=="fire-office" || breach || high,failed=name=="fire-char";
    std::vector<grid::CellCoord> candidates;
    if (high) {
        const auto around=[&](glm::dvec2 p) {
            const auto c=grid::cellAt(p.x,p.y);
            for (int ring=0;ring<=2;++ring)
                for (int x=-ring;x<=ring;++x) for (int z=-ring;z<=ring;++z)
                    if (std::max(std::abs(x),std::abs(z))==ring) candidates.push_back({c.x+x,c.z+z});
        };
        around(plan.startCentre());
        for (const auto& core:plan.metro().metros()) around(core.centre);
    }
    else for (const auto& plot:plan.plots())
        if (plot.zone==(industrial ? grid::Zone::Industrial : office ? grid::Zone::Office : grid::Zone::Residential))
            candidates.push_back(grid::cellAt(plot.centre.x,plot.centre.y));
    for (const auto cell:candidates) {
        for (auto& p:gen::planCell(plan,cell)) {
            if (p.type!=(high ? gen::BuildingType::HighRise : industrial ? gen::BuildingType::Warehouse : office ? gen::BuildingType::Office : gen::BuildingType::Victorian) || p.fuel) continue;
            const auto context=gen::interiorPlan(p,grid::cellOrigin(cell));
            if (!context || context->floors.size()<(industrial ? 1u : office ? 4u : 2u)) continue;
            if (industrial && (!context->hall || context->hall->officeFace>=0)) continue;
            if (high && context->floors.size()<26) continue;
            const auto& face=context->floors[name=="fire-vented" ? 21 : high ? 24 : office && !industrial ? 1 : 0];
            const auto at=context->world({breach ? face.bounds.centre().x-3.f : face.bounds.min.x+2.6f,face.base+1.6f,face.bounds.max.y});
            const auto burn=fire::ignite(p,cell,at,0.);
            if ((!industrial && !high && burn.vents.size()<4) || (!office && (failed ? burn.catches : !burn.falls))) continue;
            const auto pose=[&](glm::vec3 local) {
                const auto a=context->world(local);
                return glm::vec3(a.x,a.y-plan.island().ground({a.x,a.z}),a.z);
            };
            const auto& f=face.bounds;
            v.pos=pose({f.centre().x-6.f,office ? 10.f : 5.2f,f.max.y+(office ? 21.f : 14.f)});
            v.target=pose({f.centre().x,office ? 7.f : 3.2f,f.max.y-2.2f});
            if (roof) {
                const auto& top=context->floors.back();
                const auto mid=top.bounds.centre();
                const auto hit=context->world({mid.x,top.top,mid.y});
                v.pos=pose({mid.x-11.f,top.top+29.f,mid.y+20.f});
                v.target=pose({mid.x,top.top-1.f,mid.y});
                v.fov=54.f;
                if (stage && name=="fire-roof-after" && stage->play.detonations().empty()) {
                    stage->play.bombBurst(hit,{0,-1,0});
                    stage->play.stageFire(185.,hit);
                    stage->world.applyDamage(stage->play.fires().takeUpdates());
                }
                return v;
            }
            if (name=="fire-vented") {
                // Inspect an intact floor after a glass-only fire, with
                // no active lobby and no structural hits to open walls.
                const float x=f.centre().x;
                const auto hit=context->world({x,face.base+1.6f,f.max.y});
                v.pos=pose({x-3.5f,face.base+5.5f,f.max.y+9.f});
                v.target=pose({x,face.base+1.2f,f.max.y-1.6f});
                v.fov=49.f;
                if (stage && !stage->play.fires().state(cell,p.seed)) {
                    stage->play.fires().light(p,cell,hit);
                    stage->play.stageFire(185.,hit);
                    stage->world.applyDamage(stage->play.fires().takeUpdates());
                }
                return v;
            }
            if (street || name=="fire-deck") {
                const auto& base=context->floors.front().bounds;
                const float front=base.max.y;
                const float offset=name=="fire-dust" ? 4.f : -12.f;
                v.pos=pose({base.centre().x+offset,5.4f,front+20.f});
                v.target=pose({base.centre().x,1.9f,front+.7f});
                v.fov=52.f;
                if (study) {
                    v.pos=pose({base.centre().x-25.f,49.f,front+66.f});
                    v.target=pose({base.centre().x,3.f,front});
                    v.fov=65.f;
                }
                if (!street) {
                    v.pos=pose({f.centre().x-1.6f,face.base+2.5f,f.max.y+1.35f});
                    v.target=pose({f.centre().x+1.15f,face.base-1.9f,f.max.y-4.8f});
                    v.fov=69.f;
                }
                if (stage && !stage->play.fires().state(cell,p.seed)) {
                    const auto salvo=[&](int level,int hits) {
                        const auto& floor=context->floors[level];
                        const auto hit=context->world({floor.bounds.centre().x,floor.base+1.6f,floor.bounds.max.y});
                        for (int i=0;i<hits;++i)
                            stage->play.fires().impact(p,cell,{hit.x,hit.z},6.f,true,6.f,hit.y,fire::Payload::Missile);
                    };
                    salvo(24,name=="fire-street" || name=="fire-dust-bay" ? 1 : 4);
                    const bool seven=name=="fire-dust-seven";
                    if (name=="fire-wall" || name=="fire-dust" || name=="fire-dust-block" || seven) {
                        salvo(17,4);
                        salvo(7,4);
                        if (seven) for (int level:{21,14,11,4}) salvo(level,4);
                    }
                    if (name=="fire-dust" || study) {
                        stage->play.stageFire(2.85,at);
                        stage->play.stageFire(2.85,at);
                        if (study) stage->play.stageFire(2.2,at);
                    } else {
                        stage->play.stageFire(name=="fire-street" ? 17. : 132.,at);
                        stage->play.stageFire(14.,at);
                    }
                    stage->world.applyDamage(stage->play.fires().takeUpdates());
                }
                return v;
            }
            if (high || name=="fire-napalm" || name=="fire-inside") {
                const auto hit=context->world({f.centre().x,face.base+1.6f,f.max.y});
                if (high) {
                    v.pos=pose({f.centre().x-13.f,face.base+6.f,f.max.y+29.f});
                    v.target=pose({f.centre().x,face.base+1.f,f.max.y-1.f});
                    v.fov=52.f;
                }
                if (stage && !stage->play.fires().state(cell,p.seed)) {
                    const auto strike=[&] {
                        stage->play.fires().impact(p,cell,{hit.x,hit.z},6.f,true,6.f,hit.y,fire::Payload::Napalm);
                    };
                    strike();
                    if (high) {
                        stage->play.stageFire(.73,hit);
                        strike();
                    }
                    stage->play.stageFire(high ? (name=="fire-highrise" ? .33 : 122.) :
                                          (name=="fire-napalm" ? 2. : 23.),hit);
                    stage->world.applyDamage(stage->play.fires().takeUpdates());
                }
                return v;
            }
            if (breach) {
                v.pos=pose({f.centre().x-12.f,industrial ? 6.f : 10.f,f.max.y+24.f});
                v.target=pose({f.centre().x-2.f,face.base+1.f,f.max.y-1.f});
                if (stage && !stage->play.fires().state(cell,p.seed)) {
                    stage->play.fires().light(p,cell,at,true,8.f);
                    stage->play.stageFire(name=="fire-glass" ? .26 : 130.,at);
                    stage->world.applyDamage(stage->play.fires().takeUpdates());
                }
                return v;
            }
            if (name=="fire-shell" || name=="fire-collapse" || name=="fire-rubble" || name=="fire-before") {
                v.pos=pose({f.centre().x-11.f,9.f,f.max.y+16.f});
                v.target=pose({f.centre().x,1.8f,f.centre().y});
            }
            if (name=="fire-bomb" || name=="fire-bomb-after") {
                v.pos=pose({f.centre().x-25.f,39.f,f.max.y+47.f});
                v.target=pose({f.centre().x,3.f,f.centre().y});
                if (stage && stage->play.detonations().empty()) {
                    auto hit=context->world({f.centre().x,face.base+1.f,f.centre().y});
                    stage->play.bombBurst(hit,{0,-1,0});
                    stage->play.stageFire(name=="fire-bomb" ? .32 : 5.,hit);
                    stage->world.applyDamage(stage->play.fires().takeUpdates());
                }
                return v;
            }
            if (stage && name!="fire-before" && !stage->play.fires().state(cell,p.seed)) {
                auto& fires=stage->play.fires();
                if (name=="fire-rubble" || name=="fire-shell") {
                    for (int i=0;i<6;++i) fires.light(p,cell,at,true,14.f,fire::Payload::Bomb);
                } else fires.light(p,cell,at);
                if (name=="fire-rooms") {
                    stage->play.stageFire(12.,at);
                    const auto& above=context->floors[1];
                    fires.light(p,cell,context->world({above.bounds.max.x-2.f,above.base+1.6f,above.bounds.max.y}));
                }
                const double elapsed=name=="fire-shell" ? 1.9 : name=="fire-rooms" ? 10. : name=="fire-room" ? 22. : name=="fire-collapse" ? 7201. :
                                     failed ? 185. : 74.;
                // Stage exterior shots from the observer, as in live play.
                const glm::dvec3 eye(v.pos.x,v.pos.y+plan.island().ground({v.pos.x,v.pos.z}),v.pos.z);
                stage->play.stageFire(elapsed,eye);
                stage->world.applyDamage(fires.takeUpdates());
            }
            return v;
        }
    }
    return v;
}
}
