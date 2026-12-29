#include "play.hpp"
#include "lobby_preview.hpp"
#include "gen/showroom.hpp"

#include <cmath>

void Play::closeInterior() {
    if (!interior_) return;
    world_.remove(interior_->bodies);
    for (auto id : interior_->replaced) world_.bodies().AddBody(id, JPH::EActivation::DontActivate);
    lobbyBlend_ = 0.f;
    if (interior_->plan.use == gen::InteriorUse::Tower && interior_->floor == 0) {
        lobby_ = std::move(interior_->plan);
        lobbyBlend_ = 1.f;
    }
    interior_.reset();
}

bool Play::insideBuilding() const {
    if (!player_) return false;
    if (!interior_) {
        if (inSandwichShop()) return true;
        // While driving, the on-foot body stays at the boarding position.
        const auto feet=cars_.driving() ? cars_.driven()->precisePosition() : player_->position();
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
    const glm::vec3 at = p.local(player_->position());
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
    auto geometry = gen::interiorShell(find->plan,find->floor);
    find->bodies = world_.addStatic(geometry.collision);
    for (auto id : find->replaced) world_.bodies().RemoveBody(id);
    interior_ = std::move(find);
    return true;
}

bool Play::toggleInterior() {
    if (cars_.driving()) return false; // E must still dismount in a lobby.
    if (useLadder()) return true;
    // Walking across a studio threshold opens its lobby. E at the lift
    // remains the shortcut to the roof, even with the lobby already open.
    if (onFoot() && player_ && planes_.lift(player_->feet())) return false;
    if (!interior_) return openInterior(glm::vec2(0.0f));
    if (!insideBuilding()) return false;
    auto& in=*interior_;
    if (!onFoot() || boarding() || atLift() || in.jump) return true;
    // A bike left on the lobby floor can still be mounted with E. Keep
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
    if (interior_) {
        if (spawnPending_ || !player_) {
            closeInterior();
            return;
        }
        const auto& plan = interior_->plan;
        const auto at = plan.local(player_->position());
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
}

bool Play::atTicketMachine() const {
    if (!player_ || spawnPending_ || cars_.driving() || down() || flying() || riding() || boating()) return false;
    const auto feet = player_->position();
    const town::Railway& rail = plan_.railway();
    for (const auto& stop : rail.stations)
        for (const int side : {-1, 1}) {
            const glm::dvec3 d = feet - rail.platform(stop, side).machine;
            if (std::abs(d.y) < 0.9 && glm::length(glm::dvec2(d.x, d.z)) < 2.0) return true;
        }
    return false;
}

// Only draw the nearest real ground floor. Looking through the glass must
// never change the external colliders, unlock a door or select a lift.
const gen::InteriorPlan* Play::lobby(glm::dvec3 eye, float dt, float& visibility) {
    visibility = 0.f;
    if (interior_ || flying() || riding() || boating()) {
        lobbyBlend_ = 0.f;
        return nullptr;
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
        for (const auto& b : it->second.buildings) {
            if (b.type != gen::BuildingType::HighRise) continue;
            const auto* damage=fires_.state({x,z},b.seed);
            if (damage && damage->affected({damage->hit.x,1.5f,damage->hit.z})) continue;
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
        if (!keep) lobby_ = gen::interiorPlan(*selected, origin);
        if (!lobby_) return nullptr;
        lobbyBlend_ = lobby::advance(lobbyBlend_, target, dt);
    }
    visibility = glm::smoothstep(0.f, 1.f, lobbyBlend_);
    return visibility > 0.f ? &*lobby_ : nullptr;
}
