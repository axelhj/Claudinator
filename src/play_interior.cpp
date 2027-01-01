#include "play.hpp"
#include "lobby_preview.hpp"
#include "air_travel.hpp"
#include "gen/showroom.hpp"
#include "gen/shop_attendant.hpp"
#include "gen/parcel_geometry.hpp"
#include "gen/blast_openings.hpp"

#include <cmath>

void Play::closeInterior() {
    auto& room = interior_ ? interior_ : outsideRoom_;
    if (!room) return residents_.clear();
    world_.remove(room->bodies);
    for (auto id : room->replaced) world_.bodies().AddBody(id, JPH::EActivation::DontActivate);
    lobbyBlend_ = 0.f;
    if (room->floor == 0 && room->plan.broken.empty() && room->plan.breaches.empty()) {
        lobby_ = std::move(room->plan);
        lobbyBlend_ = 1.f;
        residents_.show(*lobby_,0,false);
    } else residents_.clear();
    room.reset();
}

bool Play::insideBuilding() const {
    if (!player_) return false;
    const auto feet=cars_.driving() ? cars_.driven()->precisePosition() : player_->position();
    if (!interior_) {
        if (inSandwichShop() || inArmoury()) return true;
        for (const auto& [id,c]:cells_) if (c.showroom>=0 && !c.buildingBodies[c.showroom].empty()) {
            const auto& b=c.buildings[c.showroom];
            const auto d=glm::vec2(glm::dvec2(feet.x,feet.z)-grid::cellOrigin(c.cell))-b.centre;
            const glm::vec2 q(glm::dot(b.walk.right(),d),glm::dot(b.forward,d));
            if (feet.y>=b.base-.3 && feet.y<b.base+gen::kShowHeight &&
                q==glm::clamp(q,b.footprint.min,b.footprint.max)) return true;
        }
        return false;
    }
    const auto& p = interior_->plan;
    const glm::vec3 at = p.local(feet);
    if (p.hall && at.y >= -.3f && at.y < p.hall->height + (p.hall->workshop ? 0.f : 4.5f)) {
        const auto& b = p.hall->bounds;
        if (at.x >= b.min.x && at.x <= b.max.x && at.z >= b.min.y && at.z <= b.max.y) return true;
    }
    const auto& roof = p.floors.back();
    if (p.roofParapet && at.y >= roof.top-.3f && at.y < roof.top+4.5f &&
        gen::parcel::inside(roof.bounds,p.outline,{at.x,at.z})) return true;
    for (const auto& f : p.floors)
        if (at.y>=f.base-.3f && at.y<f.top-gen::blast::slabDepth &&
            gen::parcel::inside(f.bounds,p.outline,{at.x,at.z})) return true;
    return false;
}

bool Play::openInterior(glm::vec2 input) {
    const bool bike=driving() && gen::isBike(cars_.drivenModel());
    if (interior_ || (!bike && !onFoot())) return false;
    const auto feet=bike ? car()->precisePosition() : player_->position();
    const bool walking = glm::dot(input, input) > .01f;
    const auto xz = glm::dvec2(feet.x, feet.z);
    const auto playerCell = grid::cellAt(xz.x, xz.y);
    // Replace the solid facade before the front wheel reaches it. The
    // detailed jambs and frame still decide whether the vehicle fits.
    float best=bike ? 3.1f : walking ? 1.65f : 2.45f;
    std::optional<ActiveInterior> find;
    for (int z = -1; z <= 1; ++z)
        for (int x = -1; x <= 1; ++x) {
            const grid::CellCoord coord{playerCell.x + x, playerCell.z + z};
            const auto entry = cells_.find(grid::key(coord));
            if (entry == cells_.end() || !entry->second.loaded) continue;
            const auto& c = entry->second;
            const glm::dvec2 o = grid::cellOrigin(coord);
            for (std::size_t k = 0; k < c.buildings.size(); ++k) {
                if (c.buildingBodies[k].empty()) continue;
                const auto& b = c.buildings[k];
                const bool roof = feet.y > b.base + 2.0;
                if (bike && roof) continue;
                if (!roof && walking && glm::dot(input, b.forward) > -.2f) continue;
                if (feet.y < b.base - 2.) continue;
                const glm::vec2 right(b.forward.y, -b.forward.x), delta(xz - o - glm::dvec2(b.centre));
                const float along = glm::dot(right, delta), forward = glm::dot(b.forward, delta);
                const float reach = b.type == gen::BuildingType::Civic ? 9.5f : 5.5f;
                if (along < b.footprint.min.x - 1.f || along > b.footprint.max.x + 1.f) continue;
                if (roof ? (forward < b.footprint.min.y-1.f || forward > b.footprint.max.y+1.f)
                         : std::abs(forward - b.footprint.max.y) > reach) continue;
                auto p = gen::interiorPlan(b, o);
                if (!p) continue;
                if (auto shots=shotPanes_.find(entry->first); shots!=shotPanes_.end()) {
                    auto panes=shots->second.find(b.seed);
                    if (panes!=shots->second.end()) p->broken=panes->second;
                }
                fires_.shatter(*p,coord);
                if (roof) {
                    if (!p->roofParapet || !p->stairs || p->floors.empty()) continue;
                    const auto& top = p->floors.back();
                    const auto at = p->local(feet);
                    if (std::abs(at.y-top.top)>.85f || !gen::parcel::inside(top.bounds,p->outline,{at.x,at.z})) continue;
                    const int floor = int(p->floors.size())-1;
                    find = ActiveInterior{std::move(*p), c.buildingBodies[k], {}, coord, floor};
                    best = 0.f;
                    continue;
                }
                const auto at=p->local(feet);
                const auto previous=best;
                p->entrances([&](auto door,auto aperture) {
                    const auto d=at-door;
                    const float margin=bike ? .85f : walking ? .22f : .65f;
                    if (d.z<-.2f || std::abs(d.y)>.9f || std::abs(d.x)>aperture.x+margin) return;
                    best=std::min(best,glm::length(glm::vec2(d.x,d.z)));
                });
                if (best>=previous) continue;
                find = ActiveInterior{std::move(*p), c.buildingBodies[k], {}, coord};
            }
        }
    if (!find) return false;
    if (outsideRoom_) closeInterior();
    find->bodies = world_.addStatic(gen::interiorCollision(find->plan,find->floor));
    for (auto id : find->replaced) world_.bodies().RemoveBody(id);
    interior_ = std::move(find);
    residents_.show(interior_->plan,interior_->floor,true);
    return true;
}

bool Play::toggleInterior() {
    if (cars_.driving()) return false; // F must still dismount in a lobby.
    if (inArmoury() || useLadder()) return true;
    if (onFoot() && player_ && planes_.lift(player_->feet())) return false;
    if (!interior_) return openInterior(glm::vec2(0.0f));
    if (!insideBuilding()) return false;
    auto& in=*interior_;
    if (!onFoot() || boarding() || atLift() || in.jump) return true;
    // A bike left on the lobby floor can still be mounted with F. Keep
    // parked traffic outside the wall out of the interaction.
    if (in.floor==0) {
        std::vector<phys::Vehicle*> parked;
        cars_.vehicles(parked);
        const auto& bounds=in.plan.floors.front().bounds;
        for (const auto* v:parked) {
            if (!gen::isBike(v->spec().model)) continue;
            const auto pos=in.plan.local(v->precisePosition());
            const glm::vec2 p(pos.x,pos.z);
            if (!gen::parcel::inside(bounds,in.plan.outline,p)) continue;
            if (glm::distance(player_->feet(),v->position())<Cars::kReach+v->spec().half.z)
                return false;
        }
    }
    in.jump=WindowJump::nearby(in.plan,*player_,world_);
    return true;
}

bool Play::atLift() const {
    if (!interior_ || !onFoot() || !insideBuilding()) return false;
    const auto& p = interior_->plan;
    const glm::vec3 at = p.local(player_->position());
    return p.shaft && at.z > p.shaft->max.y && glm::distance(at, p.liftAt(p.floorAt(at.y))) < 1.45f;
}

bool Play::takeLift(int floor) {
    if (!atLift() || floor < 0 || floor >= int(interior_->plan.floors.size())) return false;
    if (fire::slabGone(interior_->plan.breaches,interior_->plan.floors[floor].base)) return false;
    if (floor!=interior_->floor) rebuildInterior(floor);
    player_->teleport(interior_->plan.world(interior_->plan.liftAt(floor)));
    follow_.snap(glm::vec3(player_->position() - followOrigin_), player_->yaw());
    return true;
}

void Play::rebuildInterior(int floor) {
    auto& in = *interior_;
    auto bodies = world_.addStatic(gen::interiorCollision(in.plan,floor));
    world_.remove(in.bodies);
    in.bodies = std::move(bodies);
    in.floor = floor;
    residents_.show(in.plan,floor,true);
}

void Play::updateInterior(const phys::PlayerInput& input) {
    if (!onFoot()) climb_.reset();
    if (climb_) return;
    if (spawnPending_ || !player_ || flying() || riding() || boating()) {
        closeInterior();
        return;
    }
    const auto feet=cars_.driving() ? cars_.driven()->precisePosition() : player_->position();
    const bool bike=driving() && gen::isBike(cars_.drivenModel());
    if (outsideRoom_ && (onFoot() || bike)) {
        const auto& p=outsideRoom_->plan;
        const auto at=p.local(feet);
        const int level=p.floorAt(at.y);
        const auto& f=p.floors[std::size_t(level)];
        const glm::vec2 xz(at.x,at.z);
        if (at.y>=f.base-.3f && at.y<f.top-gen::blast::slabDepth && gen::parcel::inside(f.bounds,p.outline,xz)) {
            interior_.swap(outsideRoom_);
            rebuildInterior(level);
        }
    }
    if (interior_) {
        const auto& plan = interior_->plan;
        const auto at = plan.local(feet);
        if (insideBuilding()) {
            const int floor = plan.floorAt(at.y);
            if (floor != interior_->floor) rebuildInterior(floor);
        } else {
            bool near=false;
            plan.entrances([&](auto door,auto){ near|=glm::distance(at,door)<=(bike ? 3.8f : 2.8f); });
            if (near) return;
            const auto& b = plan.floors[std::size_t(plan.floorAt(at.y))].bounds;
            const glm::vec2 xz(at.x,at.z);
            if (gen::parcel::distance(b,plan.outline,xz)>.85f || at.y < -.5f)
                closeInterior();
        }
    } else if (bike) {
        const auto v=car()->velocity();
        const glm::vec2 travel(v.x,v.z);
        if (glm::dot(travel,travel)>.01f) openInterior(glm::normalize(travel));
    } else if (glm::dot(input.move, input.move) > .01f) {
        openInterior(input.move);
    }
    if (!interior_ && !shotPanes_.empty()) updateOutsideRoom(feet);
}

void Play::updateOutsideRoom(glm::dvec3 feet) {
    const auto here=grid::cellAt(feet.x,feet.z);
    const Cell* selected=nullptr;
    std::size_t index=0;
    float best=kShotRange;
    for (int z=here.z-1;z<=here.z+1;++z) for (int x=here.x-1;x<=here.x+1;++x) {
        const grid::CellCoord coord{x,z};
        const auto shots=shotPanes_.find(grid::key(coord));
        if (shots==shotPanes_.end()) continue;
        const auto it=cells_.find(shots->first);
        if (it==cells_.end() || !it->second.loaded) continue;
        const auto& c=it->second;
        const glm::vec2 at(glm::dvec2(feet.x,feet.z)-grid::cellOrigin(coord));
        for (std::size_t k=0;k<c.buildings.size();++k) {
            const auto& b=c.buildings[k];
            if (c.buildingBodies[k].empty() || !shots->second.contains(b.seed)) continue;
            const auto d=at-b.centre;
            const glm::vec2 q(glm::dot(glm::vec2(b.forward.y,-b.forward.x),d),glm::dot(b.forward,d));
            const float distance=gen::parcel::distance(b.footprint,b.outline,q);
            const bool same=outsideRoom_ && outsideRoom_->cell==coord && outsideRoom_->plan.seed==b.seed;
            const float score=distance-(same ? 2.f : 0.f);
            if (score>=best) continue;
            best=score;
            selected=&c;
            index=k;
        }
    }
    if (outsideRoom_) {
        if (selected && selected->cell==outsideRoom_->cell && selected->buildings[index].seed==outsideRoom_->plan.seed)
            return;
        closeInterior();
    }
    if (!selected) return;
    const auto coord=selected->cell;
    auto p=gen::interiorPlan(selected->buildings[index],grid::cellOrigin(coord));
    if (!p) return;
    p->broken=shotPanes_.at(grid::key(coord)).at(p->seed);
    fires_.shatter(*p,coord);
    auto shell=gen::interiorCollision(*p);
    const auto o=grid::cellOrigin(shell.cell);
    p->entrances([&](auto at,auto aperture) {
        const auto local=at+glm::vec3(0,aperture.y*.5f,-.1f);
        const auto door=p->world(local);
        if (std::none_of(p->breaches.begin(),p->breaches.end(),[&](const auto& b){return !b.glassOnly && b.covers(local);}))
            shell.boxes.push_back({{float(door.x-o.x),float(door.y),float(door.z-o.y)},
                                            {aperture.x,aperture.y*.5f,.1f},p->front});
    });
    outsideRoom_=ActiveInterior{std::move(*p),selected->buildingBodies[index],world_.addStatic(shell),coord};
    for (auto id:outsideRoom_->replaced) world_.bodies().RemoveBody(id);
    residents_.show(outsideRoom_->plan,0,true);
    lobbyBlend_=0.f;
}

bool Play::atTicketMachine() const {
    if (!player_ || spawnPending_ || cars_.driving() || down() || flying() || riding() || boating()) return false;
    return town::travel::machine(plan_,player_->position()).station>=0;
}

// Broken rooms take priority over an intact lobby across the street.
// An ordinary lobby preview never changes colliders or unlocks a lift.
const gen::InteriorPlan* Play::lobby(glm::dvec3 eye,float dt,float& visibility) {
    const auto* plan=selectLobby(eye,dt,visibility);
    if (plan) {
        int floor=0;
        if (outsideRoom_) {
            const auto looking=plan->floorAt(plan->local(eye).y);
            for (const auto& pane:plan->broken) if (pane.floor==looking) floor=looking;
        }
        residents_.show(*plan,floor,outsideRoom_.has_value());
    }
    return plan;
}

const gen::InteriorPlan* Play::selectLobby(glm::dvec3 eye, float dt, float& visibility) {
    visibility = 0.f;
    if (interior_ || flying() || riding() || boating()) {
        if (!interior_) residents_.clear();
        lobbyBlend_ = 0.f;
        return nullptr;
    }
    if (outsideRoom_) {
        visibility=1.f;
        return &outsideRoom_->plan;
    }
    const auto here = grid::cellAt(eye.x, eye.z);
    const float reach = lobby::range(speed());
    float best = reach, target = 0.f;
    std::optional<gen::Counter> clerk;
    const auto counter=[&](gen::Counter site) {
        const float distance=site.distance(eye);
        const float score=distance<.01f ? -3.f : distance;
        if (distance>13.f || score>=best) return;
        best=score;
        clerk=site;
    };
    const gen::Placement* selected = nullptr;
    glm::dvec2 origin{};
    bool keep = false;
    for (int z = here.z - 1; z <= here.z + 1; ++z) for (int x = here.x - 1; x <= here.x + 1; ++x) {
        const auto it = cells_.find(grid::key(grid::CellCoord{x,z}));
        if (it == cells_.end() || !it->second.loaded) continue;
        const auto o = grid::cellOrigin({x,z});
        const auto& cell=it->second;
        for (auto i:cell.towers) counter(gen::towerCounter(plan_.airfields()[i]));
        for (std::size_t k=0;k<cell.buildings.size();++k) {
            const auto& b=cell.buildings[k];
            if (cell.buildingBodies[k].empty()) continue;
            if (b.fuel || b.dealership()) {
                counter(gen::shopCounter(b,o));
                continue;
            }
            if (eye.y<b.base+.2 && gen::armoury::fits(b)) counter(gen::shopCounter(b,o));
            const auto centre = o + glm::dvec2(b.centre);
            const glm::vec2 d(glm::dvec2(eye.x, eye.z) - centre);
            const glm::vec2 q(glm::dot(d, glm::vec2(b.forward.y, -b.forward.x)), glm::dot(d, b.forward));
            const float distance = glm::distance(q, glm::clamp(q, b.footprint.min, b.footprint.max));
            const float amount = lobby::visibility(distance, float(eye.y - b.base), reach);
            if (amount <= 0.f) continue;
            const bool same = lobby_ && lobby_->seed == b.seed && glm::dvec2(lobby_->origin.x, lobby_->origin.z) == centre;
            const float score = distance - (same ? 2.f : 0.f);
            if (score >= best) continue;
            if (b.type==gen::BuildingType::Shed && !same && b.model().shed.carport) continue;
            if (b.type==gen::BuildingType::Warehouse && b.model().warehouse.annex.size().x<=0.f) continue;
            const auto* damage=fires_.state({x,z},b.seed);
            if (damage && damage->affected({damage->hit.x,1.5f,damage->hit.z})) continue;
            best = score;
            clerk.reset();
            selected = &b;
            origin = o;
            keep = same;
            target = amount;
        }
    }
    if (clerk) {
        lobbyBlend_=0;
        residents_.show(*clerk);
        return nullptr;
    }
    if (!keep && lobbyBlend_ > 0.f) {
        lobbyBlend_ = lobby::advance(lobbyBlend_, 0.f, dt);
    } else {
        if (!selected) {
            residents_.clear();
            return nullptr;
        }
        if (!keep) lobby_ = gen::groundPlan(*selected, origin);
        if (!lobby_) {
            residents_.clear();
            return nullptr;
        }
        // A tower lobby hides the exterior's temporary room linings.
        // Include exposed upper storeys even when this is only a preview.
        fires_.shatter(*lobby_,grid::cellAt(origin.x,origin.y));
        lobbyBlend_ = lobby::advance(lobbyBlend_, target, dt);
    }
    visibility = glm::smoothstep(0.f, 1.f, lobbyBlend_);
    if (visibility<=0.f) {
        residents_.clear();
        return nullptr;
    }
    return &*lobby_;
}
