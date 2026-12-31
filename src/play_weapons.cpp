#include "play.hpp"
#include "anim/knife_pose.hpp"
#include "anim/human.hpp"

#include "rng.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

bool Play::spawnStarter() {
    if (!starter_) {
        starter_ = weapons::starter(plan_);
        if (!starter_) return false;
        weapons::addStarterPickups(supplies_.pickups, *starter_);
        for (const auto& table : starter_->tables) {
            addWeaponTableCollider(table);
            supplies_.tables.push_back(table);
        }
    }
    spawn(starter_->spawn, starter_->yaw);
    return true;
}

void Play::addWeaponTableCollider(const weapons::Table& table) {
    gen::CellColliders colliders;
    colliders.cell = grid::cellAt(table.base.x, table.base.z);
    const glm::dvec2 origin = grid::cellOrigin(colliders.cell);
    const glm::vec3 base(table.base.x - origin.x, table.base.y, table.base.z - origin.y);
    const glm::vec3 forward(std::sin(table.yaw), 0.0f, std::cos(table.yaw));
    const glm::vec3 right(forward.z, 0.0f, -forward.x);
    for (const auto& part : weapons::kTableParts)
        colliders.boxes.push_back({base + right * part.centre.x + glm::vec3(0, part.centre.y, 0) +
                                   forward * part.centre.z, part.half, {forward.x, forward.z}});
    world_.addStatic(colliders);
}

bool Play::shoot(const Camera& camera, bool held) {
    if (flying()) return fireAircraft(weapons::AirWeapon::Cannon);
    if (!onFoot() || (!aiming_ && !(equipped_ && weapons::spec(inventory_.selected()).melee()))) return false;
    const glm::vec3 dir = camera.forward();
    const auto weapon=inventory_.selected();
    const auto& spec=weapons::spec(weapon);
    const auto eye=camera.precisePosition();
    const auto barrel=player_->position()+glm::dvec3(0,1.4,0);
    const auto forward=glm::dvec3(dir);
    const bool bullet=!spec.melee() && weapon!=weapons::Id::Flame && weapon!=weapons::Id::Rocket && weapon!=weapons::Id::Flare;
    // Keep the muzzle behind close panes and the impact in world precision.
    if (bullet && firstPerson()) return fire(eye,dir,held);
    JPH::BodyID body;
    glm::dvec3 target;
    const auto end=eye+forward*double(spec.range);
    if (!world_.sweepRound(eye,end,{},body,target)) target=end;
    if (bullet)
        if (const auto wheel=planes_.wheelOnRay(glm::vec3(eye),dir,float(glm::distance(eye,target))))
            target=eye+forward*(double(wheel->distance)+.04);
    const auto from=barrel+forward*.35;
    const auto ray=target-(weapon==weapons::Id::Flare ? barrel : from);
    return fire(from,glm::dot(ray,forward)>.2 ? glm::vec3(glm::normalize(ray)) : dir,held);
}

bool Play::fire(glm::dvec3 from, glm::vec3 dir, bool held) {
    if (!inventory_.fire(held)) return false;
    lastWeapon_ = inventory_.selected();
    ++shots_;
    if (crowd_) crowd_->provoke(from);
    const auto& spec = weapons::spec(lastWeapon_);
    if (!spec.melee()) offence(from,0,25);
    if (lastWeapon_==weapons::Id::Flare) {
        flares_.push_back({player_->position()+glm::dvec3(0,1.4,0),
                           glm::dvec3(dir)*weapons::Flare::kLaunch+glm::dvec3(player_->velocity())});
        return true;
    }
    if (lastWeapon_ == weapons::Id::Rocket) {
        rockets_.push_back({from, dir, spec.range});
        return true;
    }
    const bool flame = lastWeapon_ == weapons::Id::Flame;
    Rng spread(rng::hash(plan_.seed(), shots_, int(lastWeapon_)));
    for (int i = 0; i < spec.rays; ++i) {
        const glm::vec3 ray = weapons::spreadRay(dir, spec.spread, spread);
        strike(from, flame && i == 0 ? dir : ray, spec, flame, i == 0);
    }
    return true;
}

void Play::strike(glm::dvec3 origin, glm::vec3 dir, const weapons::Spec& spec, bool flame, bool central) {
    JPH::BodyID id;
    const glm::vec3 from(origin);
    glm::dvec3 point;
    const bool any=world_.sweepRound(origin,origin+glm::dvec3(dir)*double(spec.range),{},id,point);
    const float range=any ? float(glm::distance(origin,point)) : spec.range;
    if (flame && central) playerFlame(from,from+dir*range);
    if (flame && central && range > 0.6f) particles_.flameJet(glm::dvec3(from + dir * 0.6f), dir, range - 0.6f);
    if (!flame && !spec.melee()) {
        const auto tyre = planes_.wheelOnRay(from, dir, range);
        std::vector<phys::Vehicle*> vs;
        cars_.vehicles(vs);
        traffic_.vehicles(vs);
        for (phys::Vehicle* v : vs)
            if (const int w = v->wheelOnRay(from, dir, tyre ? tyre->distance : range); w >= 0) {
                const auto centre=glm::vec3(v->visualBody(1.f)*v->wheels()[std::size_t(w)][3]);
                particles_.impact(glm::dvec3(centre-dir*v->spec().wheelR),dir,fx::Kind::Rubber);
                if (!v->flat(w)) repair(v->id(),v->precisePosition(),180,police::vehiclePrice(v->spec().model),false);
                v->puncture(w);
                return;
            }
        if (tyre) {
            auto& plane=*tyre->aircraft;
            if (!plane.flat(tyre->wheel)) repair(plane.id(),plane.precisePosition(),1800,police::aircraftPrice(plane.craft()),false);
            plane.puncture(tyre->wheel);
            particles_.impact(glm::dvec3(from + dir * tyre->distance),dir,fx::Kind::Rubber);
            return;
        }
    }
    if (any) resolveStrike(id, point, from, dir, spec, flame);
}

fx::Kind Play::hitMaterial(JPH::BodyID id, glm::dvec3 point) const {
    const auto tag=world_.userData(id);
    switch (tag & phys::tag::kKind) {
    case phys::tag::kPerson:
    case phys::tag::kLimb: return fx::Kind::Blood;
    case phys::tag::kMilitary: return forces_.isPerson(battle::Key(tag)) ? fx::Kind::Blood : fx::Kind::Spark;
    case phys::tag::kCar:
    case phys::tag::kAircraft: return fx::Kind::Spark;
    case phys::tag::kPost: {
        const auto lo=grid::cellAt(point.x-3.,point.z-3.), hi=grid::cellAt(point.x+3.,point.z+3.);
        for (int x=lo.x;x<=hi.x;++x) for (int z=lo.z;z<=hi.z;++z) {
            const grid::CellCoord cell{x,z};
            const auto* trees=fires_.grove(cell);
            if (!trees) continue;
            const auto local=glm::vec2(glm::dvec2(point.x,point.z)-grid::cellOrigin(cell));
            for (const auto& t:*trees)
                if (glm::distance(local,glm::vec2(t.base.x,t.base.z))<=t.radius+.06f) return fx::Kind::Splinter;
        }
        return fx::Kind::Spark;
    }
    default: return fx::Kind::Chip;
    }
}

void Play::resolveStrike(JPH::BodyID id, glm::dvec3 exact, glm::vec3 from, glm::vec3 dir, const weapons::Spec& spec, bool flame, bool canBreach) {
    const glm::vec3 point(exact);
    if (patrols_.hit(id,flame ? 1. : double(spec.joules)/phys::Vehicle::kIgniteJ,dir*2.f,true)) {
        particles_.impact(point,dir,fx::Kind::Spark);
        return;
    }
    if (!spec.melee() && strikeParked(id,flame ? .04 : double(spec.joules)/phys::Aircraft::kBlastJ)) {
        particles_.impact(point,dir,fx::Kind::Spark);
        return;
    }
    if (flame) igniteNear(point,.82f,false,true);
    else {
        if (!spec.melee()) {
            if (const auto style=fences_.shoot(id,dir)) {
                offence(point,125);
                particles_.impact(glm::dvec3(point),dir,gen::flammable(*style) ? fx::Kind::Splinter : fx::Kind::Spark);
                return;
            }
        }
        if (breakGlass(exact,dir,id)) return;
        // A cannon projectile can open a single bay. Confirm ownership by
        // collider so a passing round cannot ignite nearby buildings.
        if (canBreach || spec.joules>=7000) {
            for (const auto& [key,c]:cells_) {
                if (!c.loaded) continue;
                for (std::size_t k=0;k<c.buildings.size();++k) {
                    const auto& p=c.buildings[k];
                    const auto& bodies=c.buildingBodies[k];
                    const auto room=[&](const auto& r) {
                        return r && r->cell==c.cell && r->plan.seed==p.seed &&
                            std::find(r->bodies.begin(),r->bodies.end(),id)!=r->bodies.end();
                    };
                    if (std::find(bodies.begin(),bodies.end(),id)==bodies.end() &&
                        !room(interior_) && !room(outsideRoom_)) continue;
                    if (strikeFacade(c.cell,p,exact)) return;
                }
            }
        }
    }
    if (interior_ && !flame && !spec.melee() &&
        std::find(interior_->bodies.begin(),interior_->bodies.end(),id) != interior_->bodies.end() &&
        interior_->plan.breakWindow(exact)) {
        const auto& p = interior_->plan;
        shotPanes_[grid::key(interior_->cell)][p.seed].push_back(p.broken.back());
        fires_.changed(interior_->cell);
        offence(point,250);
        particles_.shatter(exact,dir);
        rebuildInterior(interior_->floor);
        return;
    }
    const std::uint64_t kind = world_.userData(id) & phys::tag::kKind;
    if (kind==phys::tag::kMilitary) {
        if (!flame) particles_.impact(glm::dvec3(point),dir,hitMaterial(id,glm::dvec3(point)));
        forces_.hit(battle::Key(world_.userData(id)),spec,flame);
    } else if ((kind == phys::tag::kPerson || kind == phys::tag::kLimb) && crowd_) {
        if (strikeResident(id,true)) {
            if (!spec.melee() && !flame) particles_.impact(glm::dvec3(point),dir,fx::Kind::Blood);
        } else if (flame) crowd_->ignite(id, from,true);
        else {
            const bool bullet = !spec.melee();
            if (crowd_->hit(id, point, dir * (kShotImpulse * spec.oomph), bullet,true) && bullet)
                particles_.impact(glm::dvec3(point),dir,fx::Kind::Blood);
        }
    } else if (kind==phys::tag::kAircraft && !spec.melee()) {
        const int joules=flame ? 1000 : spec.joules;
        if (const auto* aircraft=planes_.hit(id,joules)) damageAircraft(*aircraft,double(joules)/phys::Aircraft::kBlastJ);
        if (!flame) particles_.impact(glm::dvec3(point),dir,fx::Kind::Spark);
    } else if (kind == phys::tag::kCar) {
        if (flame) {
            if (const auto* v=carTarget(id)) {
                damageCar(*v,1.);
                id=v->id();
            }
            cars_.ignite(id,traffic_);
        } else if (!spec.melee()) {
            bulletHit(id,point,dir,spec,true);
            particles_.impact(glm::dvec3(point),dir,fx::Kind::Spark);
        }
    } else if (!flame && !spec.melee()) {
        particles_.impact(glm::dvec3(point),dir,hitMaterial(id,glm::dvec3(point)));
    }
}

void Play::blastWave(glm::dvec3 centre,Explosion kind,bool player) {
    const bool bomb=kind==Explosion::FighterBomb;
    const float radius=bomb ? blast::FighterBomb::radius : kBlastReach;
    reportBlast(centre,kind!=Explosion::Normal);
    breakGlass(centre,{}, {},radius,nullptr,player);
    const auto range=(debugEye_ || player_) ? glm::distance(centre,debugEye_.value_or(focus_)) : 0.;
    if (range<(bomb ? 6000. : 1250.)) particles_.burst(centre,bomb);
    if (range>=1250.) return;
    const auto at=glm::vec3(centre);
    if (bomb) {
        cars_.wakeInBlast(centre,radius);
        fences_.blast(at,radius);
    }
    patrols_.blast(centre,radius,player);
    for (const auto& injury:residents_.blast(centre,radius)) residentInjury(injury,player);
    if (crowd_) crowd_->blast(at, radius,player);
    std::vector<phys::Vehicle*> vs;
    cars_.vehicles(vs);
    traffic_.vehicles(vs);
    for (auto* v : vs) {
        const glm::vec3 delta = v->position() - at;
        const float reach = glm::length(delta);
        if (reach >= radius) continue;
        world_.bodies().AddImpulse(v->id(), phys::toJolt((bomb ? 14500.f : 5200.f) * (1.f - reach / radius) *
                                                        glm::normalize(delta + glm::vec3(.001f, 2.0f, 0.0f))));
        if (player) damageCar(*v,1.);
        cars_.ignite(v->id(),traffic_);
    }
    if (!player_) return;
    const float reach = glm::distance(focus_, at);
    if (reach < radius) {
        hurtPlayer(bomb ? 1.f : 1.25f * (1.f - reach / radius));
        knockPlayer(glm::vec3(0, 4, 0) + (focus_ - at) * 1.5f);
    }
}

void Play::updateWeapons(float dt) {
    airHits_.clear();
    // Carry a missed release deadline for one trigger poll, never across idle frames.
    missileCooldown_=missileCooldown_>1.e-6f ? std::max(-.1f,missileCooldown_-dt) : 0.f;
    cannonCooldown_ = std::max(0.f, cannonCooldown_ - dt);
    inventory_.update(dt, trigger_ && onFoot() && aiming_);
    barrelAngle_ = std::fmod(barrelAngle_ + dt * inventory_.spin() * 45.0f, 6.2831853f);
    if (onFoot())
        for (auto& p : supplies_.pickups)
            if (!p.taken && glm::distance(glm::dvec3(player_->feet()), p.at) < (p.tableYaw ? 1.35 : 1.15)) {
                p.taken = true;
                inventory_.receive(p.id);
                equipped_ = true;
            }
    for (auto& r : rockets_) {
        const float step = std::min(r.remaining, dt * 48.0f);
        JPH::BodyID body;
        const auto next=r.at+glm::dvec3(r.dir)*double(step);
        glm::dvec3 contact;
        if (step>0.f && world_.sweepRound(r.at,next,{},body,contact)) {
            const auto at=glm::vec3(contact);
            // Keep the splash origin just outside the impacted wall so
            // that an intact hangar can shield planes on the far side.
            strikeAircraft(at-r.dir*.06f,kBlastReach,body);
            forces_.blast(at,kBlastReach,1.f);
            rocketBurst(at,body);
            r.remaining = 0.0f;
        } else {
            particles_.stream(r.at,r.dir,step);
            r.at=next;
            r.remaining -= step;
        }
    }
    std::erase_if(rockets_, [](const Rocket& r) { return r.remaining <= 0.0f; });
}

void Play::weaponDraws(const Camera& camera, std::vector<weapons::Draw>& out, bool playing, bool external) const {
    const auto eye = camera.precisePosition();
    if (playing) patrols_.weapons(out);
    if (playing && crowd_) crowd_->weaponsDraws(out);
    for (const auto& p : supplies_.pickups) {
        if (p.taken || (!playing && !p.tableYaw) || glm::distance(eye, p.at) >= 100.0) continue;
        if (p.tableYaw) {
            const auto pose = glm::rotate(glm::mat4(1), *p.tableYaw, glm::vec3(0, 1, 0));
            out.push_back({p.id, p.at, glm::rotate(pose, 1.5707963f, glm::vec3(0, 0, 1))});
        } else
            out.push_back({p.id, p.at + glm::dvec3(0, .1 * std::sin(time_ * 3.0), 0),
                           glm::rotate(glm::mat4(1.0f), float(time_), glm::vec3(0, 1, 0))});
    }
    if (!playing) return;
    forces_.tracers(out);
    for (const Rocket& r : rockets_) {
        const glm::mat4 pose = glm::inverse(glm::lookAt(glm::vec3(0), r.dir, std::abs(r.dir.y) < .99f ?
                                                       glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
        out.push_back({weapons::Id::Rocket, r.at, glm::scale(pose, glm::vec3(.23f))});
    }
    drawAirWeapons(out);
    if (descent_.active()) drawDescent(out,external);
    const bool eyes=!external && firstPerson();
    if (!eyes && inventory_.carriesBag() && !driving() && !descent_.active() && !swimming()) {
        std::vector<glm::mat4> joints;
        glm::dvec3 feet;
        if (body(feet, joints, external) && joints.size() > anim::bone::Chest) {
            const auto pose = glm::translate(joints[anim::bone::Chest], glm::vec3(0, 1.27f, .156f));
            out.push_back({weapons::Id::Count, feet, pose, 0.f, weapons::Visual::MilitaryBag});
        }
    }
    if (!onFoot() || (!aiming_ && !equipped_)) return;
    const bool hands = inventory_.selected() == weapons::Id::Hands;
    if (hands && (!eyes || inventory_.punch() <= 0.0f)) return;
    const bool knife = inventory_.selected() == weapons::Id::Knife;
    if (eyes) {
        const glm::vec3 f = camera.forward();
        const glm::vec3 up = glm::cross(camera.right(), f);
        glm::mat4 pose = glm::inverse(glm::lookAt(glm::vec3(0), f, up));
        if (hands) {
            const float reach = inventory_.punch();
            const auto wrist = glm::mix(glm::vec3(.22f, -.34f, -.24f), glm::vec3(.08f, -.06f, -.56f), reach);
            pose = glm::rotate(pose, .22f * reach, glm::vec3(0, 1, 0));
            const auto at = eye + glm::dvec3(camera.right() * wrist.x + up * wrist.y - f * wrist.z);
            out.push_back({weapons::Id::Hands, at, glm::rotate(pose, .47f, glm::vec3(1, 0, 0))});
            return;
        }
        if (knife) {
            const auto cut = anim::knifePose(inventory_.slash());
            pose = glm::rotate(pose, .65f + cut.pitch, glm::vec3(1, 0, 0));
            pose = glm::rotate(pose, cut.roll, glm::vec3(0, 0, 1));
        }
        const auto cut = anim::knifePose(inventory_.slash());
        const glm::vec3 heldAt = knife ? f * (.53f - cut.offset.z) + camera.right() * (.24f + cut.offset.x) + up * (-.25f + cut.offset.y) :
                                        f * .42f + camera.right() * .22f - up * .21f;
        out.push_back({inventory_.selected(), eye + glm::dvec3(heldAt), pose, barrelAngle_});
    } else {
        std::vector<glm::mat4> joints;
        glm::dvec3 feet;
        if (body(feet, joints, external)) {
            glm::mat4 pose = joints.back();
            out.push_back({inventory_.selected(), feet, pose, barrelAngle_});
        }
    }
}

void Play::updateCrowd(glm::vec3 focus, glm::vec2 aim, const std::vector<traffic::Obstacle>& cars, float dt) {
    const auto isLoaded = [this](glm::dvec2 p) { return loaded(p); };
    const glm::vec3 motion = driving() || boating() || doll_ ? glm::vec3(0.0f) : player_->velocity();
    if (const auto* car = cars_.driven())
        for (const auto& crash : kicks_.crashes())
            if ((crash.a == car->id() || crash.b == car->id()) && crash.speed > 7.0f) {
                crowd_->provoke(focus);
                break;
            }
    std::optional<crowd::CarTarget> target;
    if (const auto* car = cars_.driven(); car && !gen::isBike(cars_.drivenModel()) && !boarding() && health_ > 0)
        target = crowd::CarTarget{cars_.drivenId(), cars_.drivenModel(), car->body(1.0f), car->velocity()};
    crowd_->update(focus, motion, aim, isLoaded, cars, dt, true, driving() ? &traffic_ : nullptr,
                   target ? &*target : nullptr);
    if (!driving()) hurtPlayer(crowd_->takeMeleeDamage());
    else crowd_->takeMeleeDamage();
    if (const auto* assault = carAssault(); assault && assault->exit) {
        const auto victim = *assault->exit;
        const glm::mat4 body = cars_.driven()->body(1.0f);
        const auto at = glm::vec3(body * glm::vec4(victim.at, 1));
        const auto facing = glm::mat3(body) * glm::vec3(-std::sin(victim.yaw), 0, -std::cos(victim.yaw));
        const float floor = world_.groundBelow(at.x, at.z, at.y + .5f, at.y - 2);
        cars_.leave();
        clearBoarding();
        player_->teleport({at.x, floor + .05f, at.z});
        player_->face(std::atan2(facing.x, -facing.z));
        aiming_ = false;
    }
    for (const auto& shot : crowd_->takeShots()) {
        if (hostileShots_.size() < 32) hostileShots_.push_back(shot);
        const float damage = shot.id == weapons::Id::HeavyPistol ? .24f : shot.id == weapons::Id::Compact ? .12f : .16f;
        hitByShot(shot.at, shot.dir, weapons::spec(shot.id).range, damage, shot.id);
    }
}
