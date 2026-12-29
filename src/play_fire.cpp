#include "play.hpp"

#include "gen/ruins.hpp"
#include "gen/sandwich.hpp"
#include "gen/cell.hpp"
#include "gen/vegetation.hpp"

#include <algorithm>
#include <cmath>

void Play::loadCombustibles(Cell& c,gen::CellColliders& data) {
    fires_.load(c.cell,std::move(data.trees));
    if (const auto* damage=fires_.changes(c.cell))
        std::erase_if(data.cars,[&](const auto& p){return damage->bombed(p.pos) || damage->cut(p.pos,3.f);});
    for (std::size_t i=0;i<plan_.airfields().size();++i) {
        const auto& a=plan_.airfields()[i];
        const auto tower=gen::towerCentre(a);
        const auto p=a.at(tower.x,tower.y);
        if (grid::cellAt(p.x,p.y)==c.cell) c.towers.push_back(i);
    }
    c.extras.resize(c.buildings.size());
    if (!data.extras.empty()) {
        // The terrain mesh is optional. Boxes follow it in generator order.
        const auto first=std::find(c.bodies.begin(),c.bodies.end(),c.buildingBodies.front().front());
        const auto start=std::size_t(first-c.bodies.begin());
        for (auto [owner,index]:data.extras) c.extras.at(owner).push_back(c.bodies.at(start+index));
    }
    for (std::size_t k=0;k<c.buildings.size();++k) if (c.buildings[k].dealership()) {
        c.showroom=int(k);
        const auto& extras=c.extras[k];
        c.glass={extras.at(extras.size()-2),extras.back()};
    }
    refreshPosts(c);
    applyRuins(c);
}

// Jolt puts trunks, street lamps and other solid posts in a single shape.
// Replace just that compound after a blast, preserving every surviving post.
void Play::refreshPosts(Cell& cell) {
    world_.remove(cell.postBodies);
    gen::CellColliders remaining;
    remaining.cell=cell.cell;
    const auto* damage=fires_.changes(cell.cell);
    cell.missingTrees=damage ? damage->uprooted.size() : 0;
    cell.bareTrees=damage ? damage->trees.size() : 0;
    const bool filter=cell.missingTrees || cell.bareTrees || (damage && !damage->excavations.empty());
    if (filter) cell.survivingPosts(*damage,remaining.posts);
    else remaining.posts.swap(cell.posts);
    cell.postBodies=world_.addStatic(remaining);
    if (!filter) remaining.posts.swap(cell.posts);
}

void Play::applyRuins(Cell& cell) {
    const auto* changes=fires_.changes(cell.cell);
    if (!changes) return;
    if (changes->uprooted.size()!=cell.missingTrees || changes->trees.size()!=cell.bareTrees) refreshPosts(cell);
    if (cell.showroom>=0) syncGlass(cell);
    if (changes->buildings.empty()) return;
    for (std::size_t k=0;k<cell.buildings.size();++k) {
        const auto& p=cell.buildings[k];
        const auto* damage=changes->find(p.seed);
        auto& bodies=cell.buildingBodies[k];
        if (!damage) continue;
        if (bodies.empty()) {
            // Demolition can turn a previously collapsed shell into rubble.
            if (damage->stage!=fire::Stage::Rubble || !cell.shells.contains(k)) continue;
            bodies=std::move(cell.shells.at(k));
            cell.shells.erase(k);
        }
        if (interior_ && interior_->cell==cell.cell && interior_->plan.seed==p.seed) {
            if (damage->ruined()) closeInterior();
            else if (fires_.shatter(interior_->plan,cell.cell)) rebuildInterior(interior_->floor);
        }
        if (outsideRoom_ && outsideRoom_->cell==cell.cell && outsideRoom_->plan.seed==p.seed &&
            (damage->ruined() || fires_.shatter(outsideRoom_->plan,cell.cell))) closeInterior();
        if (!damage->ruined()) continue;
        if (lobby_ && lobby_->seed==p.seed) { lobby_.reset(); lobbyBlend_=0.f; }
        auto& extra=cell.extras[k];
        bodies.insert(bodies.end(),extra.begin(),extra.end());
        extra.clear();
        world_.remove(bodies);
        std::erase_if(cell.bodies,[&](auto id){return std::find(bodies.begin(),bodies.end(),id)!=bodies.end();});
        bodies.clear();
        gen::CellColliders ruin;
        ruin.cell=cell.cell;
        gen::ruinBoxes(ruin,p,*damage);
        for (const auto& d:changes->excavations) {
            std::erase_if(ruin.boxes,[&](const auto& box) {
                const auto at=grid::cellOrigin(cell.cell)+glm::dvec2(box.centre.x,box.centre.z);
                return d.intersects(at,box.forward,{box.half.x,box.half.z});
            });
        }
        auto ids=world_.addStatic(ruin);
        if (damage->stage==fire::Stage::Rubble) cell.rubble.emplace(k,ids);
        if (damage->stage==fire::Stage::Collapsed) cell.shells.emplace(k,ids);
        cell.bodies.insert(cell.bodies.end(),ids.begin(),ids.end());
    }
}

namespace {
constexpr float kBombHeat=14.f, kShellHeat=7.5f, kTrunkMargin=18.f;

glm::vec2 blastSlope(const terrain::Island& ground,glm::dvec2 at) {
    const auto slope=[&](glm::dvec2 step) {
        return float((ground.ground(at+step)-ground.ground(at-step))/(2.*glm::length(step)));
    };
    return {slope({4.,0.}),slope({0.,4.})};
}

template<class Visit>
void affectedCells(const town::Plan& plan,glm::dvec2 at,float radius,Visit visit) {
    const auto owner=grid::cellAt(at.x,at.y);
    for (int z=owner.z-1;z<=owner.z+1;++z) for (int x=owner.x-1;x<=owner.x+1;++x) {
        const grid::CellCoord c{x,z};
        if (!plan.bounds().contains(c)) continue;
        const auto local=glm::vec2(at-grid::cellOrigin(c));
        const auto gap=glm::distance(local,glm::clamp(local,glm::vec2(0),glm::vec2(grid::kCellSize)));
        if (gap<=radius+64.f) visit(c,local,gap<=radius+kTrunkMargin);
    }
}

// LOD 1 keeps the same trunks without generating the near grass.
auto trunks(const town::Plan& plan,grid::CellCoord c) {
    return gen::treeTrunks(gen::plantCell(plan,c,1));
}
}

// Worker-safe. No references to live physics, fire clocks or mutable
// loaded cells cross the boundary. Prepare for the larger blast radius.
Play::PreparedBlast Play::prepareBlast(const town::Plan& plan,glm::dvec2 at) {
    PreparedBlast data;
    if (!plan.bounds().contains(grid::cellAt(at.x,at.y))) return data;
    data.at=at;
    data.height=plan.island().ground(at);
    data.slope=blastSlope(plan.island(),at);
    affectedCells(plan,at,kBombHeat,[&](auto c,auto,bool trees) {
        auto& site=data.sites.emplace_back();
        site.cell=c;
        site.buildings=gen::planCell(plan,c);
        if (trees) site.trees=trunks(plan,c);
    });
    return data;
}

void Play::battleImpact(glm::dvec2 at,bool bomb,bool direct,bool effects,const PreparedBlast* prepared) {
    const auto owner=grid::cellAt(at.x,at.y);
    if (!plan_.bounds().contains(owner)) return;
    if (prepared && (prepared->at!=at || prepared->sites.empty())) prepared=nullptr;
    const auto& ground=plan_.island();
    const double height=prepared ? prepared->height : ground.ground(at);
    strikeArea(at,height,bomb ? kBombHeat : kShellHeat,bomb && direct,prepared);
    if (effects) {
        const glm::dvec3 centre(at.x,height+.45,at.y);
        forces_.heat(centre,bomb ? 7.f : 3.5f);
        blastWave(centre,bomb ? Explosion::Heavy : Explosion::Normal);
    }
}

void Play::strikeArea(glm::dvec2 at,double height,float radius,bool destructive,const PreparedBlast* prepared,bool dropped) {
    fences_.ignite({at.x,height+.45,at.y},radius);
    const auto owner=grid::cellAt(at.x,at.y);
    const auto gradient=prepared ? prepared->slope : blastSlope(plan_.island(),at);
    affectedCells(plan_,at,dropped ? blast::FighterBomb::ignite : radius,[&](auto c,glm::vec2 local,bool trees) {
        const PreparedBlast::Site* site=nullptr;
        if (prepared) for (const auto& candidate:prepared->sites)
            if (candidate.cell==c) { site=&candidate; break; }
        const auto apply=[&](const auto& buildings) {
            for (const auto& b:buildings) fires_.impact(b,c,at,radius,destructive,dropped ? blast::FighterBomb::core : 0.f);
        };
        // A cell can have streamed in since preparation began. Live geometry
        // and existing fire history always take precedence.
        const auto it=cells_.find(grid::key(c));
        const bool loaded=it!=cells_.end() && it->second.loaded;
        if (loaded) apply(it->second.buildings);
        else if (site) apply(site->buildings);
        else apply(gen::planCell(plan_,c));
        if (trees) {
            const bool temporary=!fires_.hasGrove(c);
            if (temporary) fires_.load(c,site ? site->trees : trunks(plan_,c));
            fires_.scorch(c,{{local.x,float(height),local.y},gradient,radius,c==owner,dropped},destructive);
            if (temporary) fires_.unload(c);
        }
        if (loaded) applyRuins(it->second);
    });
}

void Play::igniteNear(glm::dvec3 point,float radius,bool blast,bool direct) {
    fires_.heat(point,radius);
    fences_.ignite(point,radius);
    const auto here=grid::cellAt(point.x,point.z);
    for (int z=here.z-1;z<=here.z+1;++z) for (int x=here.x-1;x<=here.x+1;++x) {
        const grid::CellCoord c{x,z};
        const auto it=cells_.find(grid::key(c));
        const auto origin=grid::cellOrigin(c);
        const auto hit=glm::vec3(point-glm::dvec3(origin.x,0.,origin.y));
        auto test=[&](const gen::Placement& p) {
            if (p.fuel || hit.y<p.footing-radius) return;
            const auto* old=fires_.state(c,p.seed);
            if (old && (old->ruined() || (!direct && (!blast || !old->house)))) return;
            const auto dx=glm::vec2(hit.x,hit.z)-p.centre;
            const glm::vec2 q(glm::dot(dx,glm::vec2(p.forward.y,-p.forward.x)),glm::dot(dx,p.forward));
            if (glm::distance(q,glm::clamp(q,p.footprint.min,p.footprint.max))>radius+1.f) return;
            // Boxes include annexes and stepped tower setbacks. Check height too.
            for (const auto& box:gen::buildingBoxes(p)) {
                const auto d=hit-box.centre;
                const auto f=box.forward;
                const glm::vec3 local(d.x*f.y-d.z*f.x,d.y,d.x*f.x+d.z*f.y);
                const auto outside=local-glm::clamp(local,-box.half,box.half);
                if (glm::length(outside)>radius) continue;
                const glm::dvec3 excess(f.y*outside.x+f.x*outside.z,outside.y,
                                        f.y*outside.z-f.x*outside.x);
                fires_.light(p,c,point-excess,blast);
                break;
            }
        };
        if (it!=cells_.end() && it->second.loaded) {
            for (auto& p:it->second.buildings) test(p);
        } else if (blast && plan_.bounds().contains(c)) {
            // Missiles can outrun the physics ring.
            const auto q=glm::dvec2(hit.x,hit.z);
            if (glm::distance(q,glm::clamp(q,glm::dvec2(0.),glm::dvec2(grid::kCellSize)))<=radius+48.)
                for (auto& p:gen::planCell(plan_,c)) test(p);
        }
    }
}

// Keep the flash at contact height. Project the destruction, fire and
// tree damage onto the ground even when the bomb struck a roof.
void Play::bombBurst(glm::dvec3 at,glm::vec3 direction,JPH::BodyID direct) {
    const glm::dvec2 xz(at.x,at.z);
    if (!plan_.bounds().contains(grid::cellAt(at.x,at.z))) return;
    const auto height=plan_.island().ground(xz);
    const auto origin=glm::vec3(at)-direction*.06f;
    planes_.blast(origin,blast::FighterBomb::radius,direct);
    forces_.demolish(at,blast::FighterBomb::radius);
    strikeArea(xz,height,blast::FighterBomb::radius,true,nullptr,true);
    blastWave(at+glm::dvec3(0,.35,0),Explosion::FighterBomb);
    // The explosion and its sound belong at contact. A demolished rooftop
    // cannot support a lingering column, so root just the soot at the crater.
    plumes_.back().baseDrop=float(std::max(0.,at.y+.35-height));
    // Burning fragments land inside the scorched footprint. Never light
    // the water just beyond a quay or beach.
    const auto& land=plan_.island();
    const double phase=at.x*.27+at.z*.31;
    for (int i=0;i<8;++i) {
        const double a=phase+i*2.399963;
        const double r=blast::FighterBomb::radius*std::sqrt((i+.4)/9.);
        const auto p=xz+r*glm::dvec2(std::cos(a),std::sin(a));
        const double h=land.ground(p);
        if (h>land.inlandWaterLevel(p).value_or(0.))
            firePatches_.push_back({{p.x,h+.22,p.y},fires_.seconds(),fires_.seconds()+10.+(i*7)%13});
    }
}

void Play::incendiaryBurst(glm::dvec3 at) {
    const glm::dvec2 centre(at.x,at.z);
    const auto& land=plan_.island();
    // Disperse burning fuel, never invoke direct demolition. Retain the
    // impact at the actual height of an upper-storey or canopy strike.
    battleImpact(centre,true,false,false);
    igniteNear(at,6.f);
    blastWave(at);
    for (int i=0;i<11;++i) {
        const auto p=centre+std::sqrt(i*9.)*glm::dvec2(std::cos(i*2.4),std::sin(i*2.4));
        const double h=land.ground(p);
        if (h<=land.inlandWaterLevel(p).value_or(0.)) continue;
        firePatches_.push_back({{p.x,h+.22,p.y},fires_.seconds(),fires_.seconds()+14.+(i*7)%11});
    }
}

void Play::reportBlast(glm::dvec3 at,bool heavy) {
    plumes_.push_back({detonations_.size(),fires_.seconds()});
    detonations_.push_back({at,heavy});
}

std::vector<smoke::Source> Play::smokeSources() const {
    const auto now=fires_.seconds();
    std::vector<smoke::Source> smoke;
    smoke.reserve(mobileSmoke_.size()+fires_.active().size()+fires_.embers().size()+firePatches_.size()+plumes_.size());
    smoke.insert(smoke.end(),mobileSmoke_.begin(),mobileSmoke_.end());
    // One plume per ignition, independent of how many windows or particles
    // are close enough for detailed rendering.
    for (const auto& b:fires_.active()) {
        if (!b.view.burning()) continue;
        const float growth=float(glm::smoothstep(0.,60.,now-b.start));
        const float peak=b.view.house ? (b.view.floors>=3 ? 3.f : 2.f) : 1.65f;
        smoke.push_back({b.world(b.view.hit),glm::mix(.42f,peak,growth),float(now-b.start),
                         1.f,std::max(0.f,b.view.hit.y)});
    }
    for (const auto& e:fires_.embers()) {
        const double age=now-e.start;
        if (age<fire::kSnagAge) {
            const auto height=.68*e.tree.trunk.tip()*std::clamp(age*.09,0.,1.);
            smoke.push_back({e.tree.at()+glm::dvec3(0.,height,0.),.6f,float(age),1.f,float(height)});
        } else if (fires_.summer && age<fire::kEmberLife) {
            const float fading=float(1.-glm::smoothstep(170.,fire::kEmberLife,age));
            smoke.push_back({e.tree.at(),.19f,float(age),fading});
        }
    }
    for (const auto& patch:firePatches_) if (patch.end>now)
        smoke.push_back({patch.at,.45f,float(now-patch.start),float(std::min(1.,(patch.end-now)*.5))});
    for (const auto& plume:plumes_) {
        const auto& event=detonations_[plume.event];
        const float opacity=plume.opacity(now,event.heavy);
        if (opacity>0.f) smoke.push_back({event.at-glm::dvec3(0.,plume.baseDrop,0.),
                                        event.heavy ? 3.65f : 1.15f,float(now-plume.start),opacity});
    }
    return smoke;
}

void Play::advanceFireScene(double dt,glm::dvec3 focus,std::vector<fx::Source>& sources) {
    fires_.update(dt,focus,particles_,sources,&plan_.island());
    // Resolve secondary fires after the scene has finished iterating the
    // burning structures, including when a distant shed has streamed out.
    for (auto at:fires_.takeBottleBlasts()) {
        igniteNear(at,4.f);
        blastWave(at);
    }
}

static void groundFires(auto& patches,double now,glm::dvec3 focus,std::vector<fx::Source>& sources) {
    std::erase_if(patches,[&](auto& p){return p.end<=now;});
    for (auto& patch:patches) {
        if (glm::distance(focus,patch.at)>600.) continue;
        const float strength=std::min(1.,(patch.end-now)*.5);
        sources.push_back({patch.at,{},.6f*strength,1.3f*strength});
    }
}

void Play::updateFires(float dt,bool spectator) {
    if (!spectator) debugEye_.reset();
    std::erase_if(plumes_,[&](const blast::Plume& p) {
        return p.opacity(fires_.seconds(),detonations_[p.event].heavy)<=0.f;
    });
    // Reuse the mobile source pass for both the close particle system and
    // remote columns, including damage smoke before a vehicle ignites.
    std::vector<fx::Source> sources;
    mobileSmoke_.clear();
    const auto collect=[&](const auto& group,float scale) {
        const auto first=sources.size();
        group.fires(sources);
        for (auto i=first;i<sources.size();++i) {
            const auto& source=sources[i];
            const float weight=std::max(source.fire,.72f*source.smoke);
            if (weight>0.f) mobileSmoke_.push_back({source.at,scale*weight});
        }
    };
    fences_.updateFire(dt,fires_);
    collect(fences_,.55f);
    collect(cars_,1.f);
    collect(traffic_,1.2f);
    collect(planes_,2.45f);
    collect(forces_,1.f);
    if (crowd_) collect(*crowd_,.32f);
    groundFires(firePatches_,fires_.seconds(),debugEye_.value_or(focus_),sources);
    const bool heat=fires_.seconds()>=nextHeat_;
    if (heat) {
        nextHeat_=fires_.seconds()+.5;
        for (const auto& s:sources) if (s.fire>.52f) igniteNear(s.at,1.35f);
    }
    const auto structures=sources.size();
    advanceFireScene(dt,debugEye_.value_or(focus_),sources);
    if (heat) for (auto i=structures;i<sources.size();++i)
        if (sources[i].fire>.52f) fences_.ignite(sources[i].at,1.35f);
    if (fireRevision_!=fires_.revision()) {
        fireRevision_=fires_.revision();
        for (auto& [id,cell]:cells_) if (cell.loaded) applyRuins(cell);
    }
    if (!spectator && heat)
        for (const auto& source:sources) if (source.fire>.52f) forces_.heat(source.at,1.9f);
    if (!spectator) updateFireDamage(sources,dt);
    particles_.update(sources,kWind,dt);
}

// Deterministic capture helper. Skip dormant time, then warm the normal
// particle simulation at its usual timestep, leaving gameplay time alone.
void Play::stageFire(double elapsed,glm::dvec3 focus) {
    std::vector<fx::Source> sources;
    const auto warm=std::min(3.,elapsed);
    particles_.update({},kWind,float(elapsed-warm));
    advanceFireScene(elapsed-warm,focus,sources);
    for (int i=0;i<int(warm*60.);++i) {
        sources.clear();
        groundFires(firePatches_,fires_.seconds(),focus,sources);
        advanceFireScene(1./60.,focus,sources);
        particles_.update(sources,kWind,1.f/60.f);
    }
}
