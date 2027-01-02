#include "play.hpp"
#include "gen/cell.hpp"
#include "gen/ruins.hpp"
#include "gen/roof_damage.hpp"
#include "gen/parcel_damage.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace weapons {

AirBuildings::Block& AirBuildings::block(grid::CellCoord cell) {
    constexpr std::size_t capacity=96;
    auto [it,added]=cache_.try_emplace(grid::key(cell));
    auto& result=it->second;
    result.used=++clock_;
    if (!added) return result;
    if (cache_.size()>capacity) {
        cache_.erase(std::min_element(cache_.begin(),cache_.end(),[](const auto& a,const auto& b) {
            return a.second.used<b.second.used;
        }));
    }
    for (const auto& p:gen::planCell(plan_,cell)) {
        const auto half=glm::max(glm::abs(p.footprint.min),glm::abs(p.footprint.max));
        const auto f=glm::abs(p.forward);
        result.plots.push_back({p,half.x*glm::vec2(f.y,f.x)+half.y*f+8.f});
    }
    return result;
}

static bool clipBox(glm::dvec3 from,glm::dvec3 delta,const gen::ColliderBox& box,double& best,
                    town::Outline outline={},const gen::ColliderBox* whole=nullptr) {
    const auto f=glm::dvec2(box.forward);
    const auto local=[&](glm::dvec3 v) {
        return glm::dvec3(f.y*v.x-f.x*v.z,v.y,f.x*v.x+f.y*v.z);
    };
    const auto start=local(from-glm::dvec3(box.centre)), step=local(delta);
    double enter=0.,leave=best;
    for (int i=0;i<3;++i) {
        const double half=box.half[i];
        if (std::abs(step[i])<1.e-10) {
            if (std::abs(start[i])>half) return false;
            continue;
        }
        const double a=(-half-start[i])/step[i], b=(half-start[i])/step[i];
        enter=std::max(enter,std::min(a,b));
        leave=std::min(leave,std::max(a,b));
        if (enter>leave) return false;
    }
    if (outline.angular()) {
        const auto& original=whole ? *whole : box;
        const auto q=local(from-glm::dvec3(original.centre));
        if (!gen::parcel::clipRay(outline,{original.half.x,original.half.z},
            {q.x,q.z},{step.x,step.z},enter,leave)) return false;
    }
    if (enter>=best) return false;
    best=enter;
    return true;
}

std::optional<AirBuildings::Hit> AirBuildings::trace(glm::dvec3 start,glm::dvec3 end,
                                                    const Owners& owners,const fire::Scene& fires) {
    const auto lo=grid::cellAt(std::min(start.x,end.x)-margin,std::min(start.z,end.z)-margin);
    const auto hi=grid::cellAt(std::max(start.x,end.x)+margin,std::max(start.z,end.z)+margin);
    const auto delta=end-start;
    const auto span=glm::abs(glm::vec2(delta.x,delta.z))*.5f;
    std::optional<Hit> result;
    double best=1.;
    for (int x=lo.x;x<=hi.x;++x) for (int z=lo.z;z<=hi.z;++z) {
        const grid::CellCoord cell{x,z};
        if (!plan_.bounds().contains(cell)) continue;
        const auto live=owners.find(grid::key(cell));
        if (live!=owners.end() && live->second.loaded) continue;
        const auto origin=grid::cellOrigin(cell);
        const auto from=start-glm::dvec3(origin.x,0,origin.y);
        const glm::vec2 mid(from.x+.5*delta.x,from.z+.5*delta.z);
        const auto* damage=fires.changes(cell);
        for (auto& plot:block(cell).plots) {
            const auto& p=plot.building;
            if (glm::any(glm::greaterThan(glm::abs(mid-p.centre),plot.reach+span))) continue;
            const auto* state=damage ? damage->find(p.seed) : nullptr;
            if (state && gen::useRemains(p,*state)) {
                if (state->stage==fire::Stage::Rubble) continue;
                gen::CellColliders shell;
                gen::ruinBoxes(shell,p,*state);
                for (const auto& box:shell.boxes)
                    if (clipBox(from,delta,box,best)) result=Hit{cell,p,start+delta*best};
                continue;
            }
            if (plot.boxes.empty()) plot.boxes=gen::buildingBoxes(p);
            const bool opened=state && std::any_of(state->breaches.begin(),state->breaches.end(),
                                                    [](const auto& b){return b.roof;});
            for (const auto& box:plot.boxes) {
                const auto test=[&](const gen::ColliderBox& part) {
                    if (clipBox(from,delta,part,best,p.outline,&box)) result=Hit{cell,p,start+delta*best};
                };
                if (!opened) test(box);
                else gen::roof::shell(p,box,*state,[&](auto part,auto){test(part);});
            }
        }
    }
    return result;
}

}

bool Play::armedAircraft() const {
    const auto* aircraft = plane();
    return aircraft && gen::armed(aircraft->craft()) && !aircraft->crashed() && !down();
}

bool Play::firePayload() {
    if (!armedAircraft()) return false;
    return fireAircraft(plane()->heli() ? weapons::AirWeapon::Incendiary : weapons::AirWeapon::Bomb);
}

bool Play::fireAircraft(weapons::AirWeapon weapon) {
    using weapons::AirWeapon;
    if (!armedAircraft()) return false;
    const bool drop=weapon==AirWeapon::Bomb;
    const bool bomber=plane()->craft()==gen::Craft::Bomber;
    if (bomber && weapon==AirWeapon::Missile) return false;
    if ((drop && plane()->heli()) || (weapon==AirWeapon::Incendiary && !plane()->heli())) return false;
    const bool ordnance=weapon!=AirWeapon::Cannon;
    auto& timer = ordnance ? missileCooldown_ : cannonCooldown_;
    if (timer > 1.e-6f) return false;
    if (ordnance) timer=std::min(0.f,timer)+(bomber ? 1.f/3.f : drop ? .65f : .34f);
    else timer=.07f;
    const auto* aircraft = plane();
    const float side = leftRail_ ? -1.f : 1.f;
    const auto muzzle = bomber ? glm::vec3(0, 2.25f, 8.04f) :
                        aircraft->heli() ? glm::vec3(0, .66f, 3.38f) : glm::vec3(.39f, 1.67f, 6.27f);
    const auto rail = aircraft->heli() ? glm::vec3(side * 1.58f, 1.05f, 1.42f)
                                       : glm::vec3(side * 2.85f, 1.28f, .55f);
    const auto at = aircraft->worldPoint(drop ? glm::vec3(0,.35f,0) : ordnance ? rail : muzzle);
    const auto round = weapons::AirRound::launch(at, aircraft->forward(), aircraft->velocity(), weapon);
    airShots_.push_back({round, aircraft->id()});
    offence(at,0,ordnance ? 250 : 25);
    if (round.powered()) leftRail_ = !leftRail_;
    shots_.add(ordnance ? weapons::Id::Rocket : weapons::Id::Machine,at,drop);
    return true;
}

void Play::updateAirWeapons(float dt) {
    if (airShots_.empty()) return;
    const auto& island = plan_.island();
    const auto clearance = [&](glm::dvec3 p) {
        const glm::dvec2 xz(p.x, p.z);
        double y = island.inlandWaterLevel(xz).value_or(0.);
        if (!loaded(xz)) y = std::max(y, island.ground(xz));
        return p.y - y;
    };
    std::erase_if(airShots_, [&](AirShot& shot) {
        auto& round = shot.flight;
        for (double left = dt; left > 0 && round.alive();) {
            const auto start = round.position;
            const double step = std::min(left, 1. / 90.);
            round.advance(step);
            left -= step;
            const auto delta = round.position - start;
            if (glm::dot(delta, delta) < 1.e-12) continue;
            const auto dir = glm::vec3(glm::normalize(delta));
            JPH::BodyID body;
            glm::dvec3 hit;
            bool solid = world_.sweepRound(start, round.position, shot.source, body, hit);
            const auto end = solid ? hit : round.position;
            if (clearance(end) <= 0.) {
                auto a = start, b = end;
                for (int i = 0; i < 8; ++i) {
                    const auto mid = (a + b) * .5;
                    if (clearance(mid) > 0.) a = mid;
                    else b = mid;
                }
                hit = b;
                body = JPH::BodyID();
                solid = true;
            }
            const auto building=airBuildings_.trace(start,solid ? hit : round.position,cells_,fires_);
            if (building) {
                hit=building->point;
                body=JPH::BodyID();
            } else if (!solid) {
                if (round.powered() && round.age < 3.)
                    particles_.stream(start, dir, float(glm::length(delta)));
                continue;
            }
            airHits_.push_back({hit,round.weapon});
            const auto point = glm::vec3(hit);
            if (round.weapon==weapons::AirWeapon::Incendiary || round.weapon==weapons::AirWeapon::Bomb) {
                const glm::dvec2 at(hit.x,hit.z);
                const double water=island.inlandWaterLevel(at).value_or(0.);
                if (hit.y<=water+.02 && island.ground(at)<water) {
                    particles_.splash(hit,true);
                    detonations_.push_back({hit,round.weapon==weapons::AirWeapon::Bomb});
                } else if (round.weapon==weapons::AirWeapon::Bomb) {
                    bombBurst(hit,dir,body);
                } else { forces_.blast(hit,kBlastReach,.75f); incendiaryBurst(hit); }
            } else if (round.powered()) {
                strikeAircraft(point - dir * .06f, kBlastReach, body);
                forces_.blast(hit,kBlastReach,1.f);
                rocketBurst(point,body);
            } else {
                if (!body.IsInvalid()) {
                    auto cannon = weapons::spec(weapons::Id::Machine);
                    cannon.joules = round.joules();
                    cannon.oomph *= std::sqrt(float(cannon.joules) / weapons::AirRound::kMuzzleEnergy);
                    resolveStrike(body, hit, glm::vec3(start), dir, cannon, false, round.breaksCladding());
                } else if (building) {
                    if (!round.breaksCladding() || !strikeFacade(building->cell,building->building,hit))
                        particles_.impact(hit,dir,fx::Kind::Chip);
                } else {
                    const glm::dvec2 at(hit.x,hit.z);
                    if (island.ground(at)<island.inlandWaterLevel(at).value_or(0.)) particles_.splash(hit,false);
                    else particles_.impact(hit,dir,fx::Kind::Chip);
                }
            }
            return true;
        }
        return !round.alive();
    });
}

void Play::drawAirWeapons(std::vector<weapons::Draw>& out) const {
    for (const auto& shot : airShots_) {
        const auto& round = shot.flight;
        const auto dir = glm::vec3(glm::length(round.velocity)>.01 ? glm::normalize(round.velocity) : round.axis);
        const auto up = std::abs(dir.y) < .99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        const auto rotation = glm::inverse(glm::lookAt(glm::vec3(0), dir, up));
        out.push_back({weapons::Id::Count, round.position, rotation, 0.f, weapons::airVisual(round.weapon)});
    }
}

void Play::updateFlares(float dt) {
    const auto& land=plan_.island();
    const glm::vec3 wind(kWind.x,0.f,kWind.y);
    std::erase_if(flares_,[&](weapons::Flare& f) {
        for (double left=dt;left>0. && f.alive();) {
            const auto start=f.position;
            const double step=f.resting ? left : std::min(left,1./60.);
            f.advance(step,kWind);
            left-=step;
            if (!f.resting) {
                JPH::BodyID body;
                glm::dvec3 hit;
                bool solid=world_.sweepRound(start,f.position,{},body,hit);
                if (!solid) hit=f.position;
                const glm::dvec2 at(hit.x,hit.z);
                const double water=land.inlandWaterLevel(at).value_or(0.);
                // Terrain and water still stop a descending flare if the
                // player drove far enough away to drop its physics cell.
                if (hit.y<=water && land.ground(at)<water) {
                    particles_.splash({hit.x,water,hit.z},false);
                    return true;
                }
                if (!solid && !loaded(at)) {
                    const double ground=land.ground(at);
                    if (hit.y<=ground) { solid=true; hit.y=ground; }
                }
                // Crowns and shrubs have no solid collider. Sweep the
                // short luminous segment only up to the nearest wall.
                if (flareDry_) playerFlame(start,hit,.09);
                if (solid) {
                    if (flareDry_) igniteNear(hit,.43f,false,true);
                    const auto dir=glm::normalize(f.velocity);
                    particles_.impact(hit,glm::vec3(dir),fx::Kind::Spark);
                    f.land(hit-.055*dir);
                    f.nextPuff=f.age;
                }
            }
            if (f.age>=f.nextPuff) {
                const auto speed=float(glm::length(f.velocity));
                particles_.trail(f.position,wind,.012f*speed);
                f.nextPuff=f.age+1./std::clamp(speed*1.35f,9.f,60.f);
            }
        }
        if (!f.alive()) return true;
        const float pulse=.93f+.07f*std::sin(float(f.age)*36.f);
        const float fade=float(glm::smoothstep(0.,2.,f.kLife-f.age));
        particles_.signal(f.position,float(f.age),fade*pulse);
        return false;
    });
}
