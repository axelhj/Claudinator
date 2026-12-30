#include "play.hpp"
#include "lobby_preview.hpp"
#include "gen/showroom.hpp"

#include <cmath>

void Play::closeInterior() {
    auto& room = interior_ ? interior_ : outsideRoom_;
    if (!room) return;
    world_.remove(room->bodies);
    for (auto id : room->replaced) world_.bodies().AddBody(id, JPH::EActivation::DontActivate);
    lobbyBlend_ = 0.f;
    if (room->floor == 0 && room->plan.broken.empty() && room->plan.breaches.empty()) {
        lobby_ = std::move(room->plan);
        lobbyBlend_ = 1.f;
    }
    room.reset();
}

bool Play::insideBuilding() const {
    if (!player_) return false;
    // While driving, the on-foot body stays at the boarding position.
    const auto feet=cars_.driving() ? cars_.driven()->precisePosition() : player_->position();
    if (!interior_) {
        if (inSandwichShop()) return true;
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
        at.x >= roof.bounds.min.x && at.x <= roof.bounds.max.x &&
        at.z >= roof.bounds.min.y && at.z <= roof.bounds.max.y) return true;
    for (const auto& f : p.floors)
        if (at.y >= f.base - .3f && at.y < f.top && at.x >= f.bounds.min.x && at.x <= f.bounds.max.x &&
            at.z >= f.bounds.min.y && at.z <= f.bounds.max.y) return true;
    return false;
}

bool Play::openInterior(glm::vec2 input) {
    if (!onFoot() || interior_) return false;
    const auto feet = player_->position();
    const bool walking = glm::dot(input, input) > .01f;
    const auto xz = glm::dvec2(feet.x, feet.z);
    const auto playerCell = grid::cellAt(xz.x, xz.y);
    float best = walking ? 1.65f : 2.45f;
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
                    // Open the stairwell before a player arriving from above
                    // reaches its doorway. The outside collider caps the stairs.
                    if (!p->roofParapet || !p->stairs || p->floors.empty()) continue;
                    const auto& top = p->floors.back();
                    const auto at = p->local(feet);
                    if (std::abs(at.y-top.top) > .85f || at.x < top.bounds.min.x || at.x > top.bounds.max.x ||
                        at.z < top.bounds.min.y || at.z > top.bounds.max.y) continue;
                    const int floor = int(p->floors.size())-1;
                    find = ActiveInterior{std::move(*p), c.buildingBodies[k], {}, coord, floor};
                    best = 0.f;
                    continue;
                }
                const glm::vec3 d = p->local(feet) - p->door;
                const float distance = glm::length(glm::vec2(d.x, d.z));
                if (d.z < -.2f || std::abs(d.y) > .9f || distance >= best ||
                    std::abs(d.x) > p->aperture.x + (walking ? .22f : .65f)) continue;
                best = distance;
                find = ActiveInterior{std::move(*p), c.buildingBodies[k], {}, coord};
            }
        }
    if (!find) return false;
    if (outsideRoom_) closeInterior();
    auto geometry = gen::interiorShell(find->plan,find->floor);
    find->bodies = world_.addStatic(geometry.collision);
    for (auto id : find->replaced) world_.bodies().RemoveBody(id);
    interior_ = std::move(find);
    return true;
}

bool Play::toggleInterior() {
    if (cars_.driving()) return false; // F must still dismount in a lobby.
    if (useLadder()) return true;
    // Walking across a studio threshold opens its lobby. F at the lift
    // remains the shortcut to the roof, even with the lobby already open.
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
            if (p!=glm::clamp(p,bounds.min,bounds.max)) continue;
            if (glm::distance(player_->feet(),v->position())<Cars::kReach+v->spec().half.z)
                return false;
        }
    }
    in.jump=WindowJump::nearby(in.plan,*player_,world_);
    return true;
}

bool Play::atLift() const {
    if (!interior_ || !onFoot() || !insideBuilding() || interior_->plan.use != gen::InteriorUse::Tower) return false;
    const auto& p = interior_->plan;
    const glm::vec3 at = p.local(player_->position());
    return p.shaft && at.z > p.shaft->max.y && glm::distance(at, p.liftAt(p.floorAt(at.y))) < 1.45f;
}

bool Play::takeLift(int floor) {
    if (!atLift() || floor < 0 || floor >= int(interior_->plan.floors.size())) return false;
    if (fire::slabGone(interior_->plan.breaches,interior_->plan.floors[floor].base)) return false;
    player_->teleport(interior_->plan.world(interior_->plan.liftAt(floor)));
    follow_.snap(glm::vec3(player_->position() - followOrigin_), player_->yaw());
    return true;
}

void Play::rebuildInterior(int floor) {
    auto& in = *interior_;
    auto geometry = gen::interiorShell(in.plan,floor);
    auto bodies = world_.addStatic(geometry.collision);
    world_.remove(in.bodies);
    in.bodies = std::move(bodies);
    in.floor = floor;
}

void Play::updateInterior(const phys::PlayerInput& input) {
    if (!onFoot()) climb_.reset();
    if (climb_) return;
    if (spawnPending_ || !player_ || flying() || riding() || boating()) {
        closeInterior();
        return;
    }
    const auto feet=cars_.driving() ? cars_.driven()->precisePosition() : player_->position();
    if (outsideRoom_ && onFoot()) {
        // A player can jump back through a low broken pane without using F.
        const auto& p=outsideRoom_->plan;
        const auto at=p.local(feet);
        const int level=p.floorAt(at.y);
        const auto& f=p.floors[std::size_t(level)];
        const glm::vec2 xz(at.x,at.z);
        if (at.y>=f.base-.3f && at.y<f.top && xz==glm::clamp(xz,f.bounds.min,f.bounds.max)) {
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
        } else if (glm::distance(at,plan.door) > 2.8f) {

            const auto& b = plan.floors[std::size_t(plan.floorAt(at.y))].bounds;
            const glm::vec2 xz(at.x,at.z);
            if (glm::distance(xz,glm::clamp(xz,b.min,b.max)) > .85f || at.y < -.5f)
                closeInterior();
        }
    } else if (glm::dot(input.move, input.move) > .01f) {
        openInterior(input.move);
    }
    if (!interior_ && !shotPanes_.empty()) updateOutsideRoom(feet);
}

// Keep one real shell near the player. A closed entrance still behaves like
// a door, while rays through a shot pane can reach the room behind it.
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
            const float distance=glm::distance(q,glm::clamp(q,b.footprint.min,b.footprint.max));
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
    auto shell=gen::interiorShell(*p,0);
    const auto o=grid::cellOrigin(shell.collision.cell);
    const auto door=p->world(p->door+glm::vec3(0,p->aperture.y*.5f,-.1f));
    if (std::none_of(p->breaches.begin(),p->breaches.end(),[&](const auto& b){return !b.glassOnly && b.covers(p->local(door));}))
        shell.collision.boxes.push_back({{float(door.x-o.x),float(door.y),float(door.z-o.y)},
                                     {p->aperture.x,p->aperture.y*.5f,.1f},p->front});
    outsideRoom_=ActiveInterior{std::move(*p),selected->buildingBodies[index],world_.addStatic(shell.collision),coord};
    for (auto id:outsideRoom_->replaced) world_.bodies().RemoveBody(id);
    lobbyBlend_=0.f;
}

bool Play::atTicketMachine() const {
    if (!player_ || spawnPending_ || cars_.driving() || down() || flying() || riding() || boating()) return false;
    const auto feet = player_->position();
    for (const auto& stop:plan_.localRail().stations) {
        const auto d=feet-stop.platform.machine;
        if (std::abs(d.y)<.9 && glm::length(glm::dvec2(d.x,d.z))<2.) return true;
    }
    const town::Railway& rail = plan_.railway();
    for (const auto& stop : rail.stations)
        for (const int side : {-1, 1}) {
            const glm::dvec3 d = feet - rail.platform(stop, side).machine;
            if (std::abs(d.y) < 0.9 && glm::length(glm::dvec2(d.x, d.z)) < 2.0) return true;
        }
    return false;
}

// Broken rooms take priority over an intact lobby across the street.
// An ordinary lobby preview never changes colliders or unlocks a lift.
const gen::InteriorPlan* Play::lobby(glm::dvec3 eye, float dt, float& visibility) {
    visibility = 0.f;
    if (interior_ || flying() || riding() || boating()) {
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
    const gen::Placement* selected = nullptr;
    glm::dvec2 origin{};
    bool keep = false;
    for (int z = here.z - 1; z <= here.z + 1; ++z) for (int x = here.x - 1; x <= here.x + 1; ++x) {
        const auto it = cells_.find(grid::key(grid::CellCoord{x,z}));
        if (it == cells_.end() || !it->second.loaded) continue;
        const auto o = grid::cellOrigin({x,z});
        const auto& cell=it->second;
        for (std::size_t k=0;k<cell.buildings.size();++k) {
            const auto& b=cell.buildings[k];
            if (cell.buildingBodies[k].empty() || b.fuel || b.dealership()) continue;
            const auto centre = o + glm::dvec2(b.centre);
            const glm::vec2 d(glm::dvec2(eye.x, eye.z) - centre);
            const glm::vec2 q(glm::dot(d, glm::vec2(b.forward.y, -b.forward.x)), glm::dot(d, b.forward));
            const float distance = glm::distance(q, glm::clamp(q, b.footprint.min, b.footprint.max));
            const float amount = lobby::visibility(distance, float(eye.y - b.base), reach);
            if (amount <= 0.f) continue;
            const bool same = lobby_ && lobby_->seed == b.seed && glm::dvec2(lobby_->origin.x, lobby_->origin.z) == centre;
            // Do not alternate between opposite sides of the street near the centre line.
            const float score = distance - (same ? 2.f : 0.f);
            if (score >= best) continue;
            // Open carports and windowless loading halls have no street glazing.
            if (b.type==gen::BuildingType::Shed && !same && b.model().shed.carport) continue;
            if (b.type==gen::BuildingType::Warehouse && b.model().warehouse.annex.size().x<=0.f) continue;
            const auto* damage=fires_.state({x,z},b.seed);
            if (damage && damage->affected({damage->hit.x,1.5f,damage->hit.z})) continue;
            best = score;
            selected = &b;
            origin = o;
            keep = same;
            target = amount;
        }
    }
    if (!keep && lobbyBlend_ > 0.f) {
        lobbyBlend_ = lobby::advance(lobbyBlend_, 0.f, dt);
    } else {
        if (!selected) return nullptr;
        if (!keep) lobby_ = gen::groundPlan(*selected, origin);
        if (!lobby_) return nullptr;
        lobbyBlend_ = lobby::advance(lobbyBlend_, target, dt);
    }
    visibility = glm::smoothstep(0.f, 1.f, lobbyBlend_);
    return visibility > 0.f ? &*lobby_ : nullptr;
}
