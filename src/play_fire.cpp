#include "play.hpp"

#include "gen/ruins.hpp"
#include "gen/cell.hpp"
#include "gen/vegetation.hpp"

#include <algorithm>
#include <cmath>

void Play::loadCombustibles(Cell& c,gen::CellColliders& data) {
    fires_.load(c.cell,std::move(data.trees));
    c.extras.resize(c.buildings.size());
    if (!data.extras.empty()) {
        // The terrain mesh is optional. Boxes follow it in generator order.
        const auto first=std::find(c.bodies.begin(),c.bodies.end(),c.buildingBodies.front().front());
        const auto start=std::size_t(first-c.bodies.begin());
        for (auto [owner,index]:data.extras) c.extras.at(owner).push_back(c.bodies.at(start+index));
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
    if (const auto* damage=fires_.changes(cell.cell)) {
        cell.missingTrees=damage->uprooted.size();
        if (cell.missingTrees)
            std::erase_if(cell.posts,[&](auto& p){return damage->missing(p.base);});
    }
    remaining.posts.swap(cell.posts);
    cell.postBodies=world_.addStatic(remaining);
    remaining.posts.swap(cell.posts);
}

void Play::applyRuins(Cell& cell) {
    const auto* changes=fires_.changes(cell.cell);
    if (!changes) return;
    if (changes->uprooted.size()!=cell.missingTrees) refreshPosts(cell);
    if (changes->buildings.empty()) return;
    for (std::size_t k=0;k<cell.buildings.size();++k) {
        const auto& p=cell.buildings[k];
        const auto* damage=changes->find(p.seed);
        auto& bodies=cell.buildingBodies[k];
        if (!damage || bodies.empty()) continue;
        if (interior_ && interior_->cell==cell.cell && interior_->plan.seed==p.seed) {
            if (damage->ruined()) closeInterior();
            else if (fires_.shatter(interior_->plan,cell.cell)) rebuildInterior(interior_->floor);
        }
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
        auto ids=world_.addStatic(ruin);
        cell.bodies.insert(cell.bodies.end(),ids.begin(),ids.end());
    }
}

void Play::battleImpact(glm::dvec2 at,bool bomb,bool direct) {
    const auto owner=grid::cellAt(at.x,at.y);
    if (!plan_.bounds().contains(owner)) return;
    const auto& ground=plan_.island();
    const double height=ground.ground(at);
    const float radius=bomb ? 14.f : 7.5f;
    const bool destructive=bomb && direct;
    const auto slope=[&](glm::dvec2 step) {
        return float((ground.ground(at+step)-ground.ground(at-step))/(2.*glm::length(step)));
    };
    const glm::vec2 gradient(slope({4.,0.}),slope({0.,4.}));
    for (int z=owner.z-1;z<=owner.z+1;++z) for (int x=owner.x-1;x<=owner.x+1;++x) {
        const grid::CellCoord c{x,z};
        if (!plan_.bounds().contains(c)) continue;
        const auto local=glm::vec2(at-grid::cellOrigin(c));
        const auto gap=glm::distance(local,glm::clamp(local,glm::vec2(0),glm::vec2(grid::kCellSize)));
        if (gap>radius+64.f) continue;
        const auto apply=[&](const auto& buildings) {
            for (const auto& b:buildings) fires_.impact(b,c,at,radius,destructive);
        };
        const auto it=cells_.find(grid::key(c));
        if (it!=cells_.end() && it->second.loaded) apply(it->second.buildings);
        else apply(gen::planCell(plan_,c));
        if (gap>radius+18.f) continue;
        // Outside the physics ring LOD 1 has the same tree positions and
        // omits the expensive grass. Retain the grove only while it burns.
        const bool temporary=!fires_.hasGrove(c);
        if (temporary) fires_.load(c,gen::treeTrunks(gen::plantCell(plan_,c,1)));
        fires_.scorch(c,{{local.x,float(height),local.y},gradient,radius,c==owner},destructive);
        if (temporary) fires_.unload(c);
        if (it!=cells_.end() && it->second.loaded) applyRuins(it->second);
    }
    const glm::dvec3 centre(at.x,height+.45,at.y);
    if ((!debugEye_ && !player_) || glm::distance(centre,debugEye_.value_or(focus_))<1250.) blastWave(centre);
}

void Play::igniteNear(glm::dvec3 point,float radius,bool blast) {
    fires_.heat(point,radius);
    const auto here=grid::cellAt(point.x,point.z);
    for (int z=here.z-1;z<=here.z+1;++z) for (int x=here.x-1;x<=here.x+1;++x) {
        const grid::CellCoord c{x,z};
        const auto it=cells_.find(grid::key(c));
        const auto origin=grid::cellOrigin(c);
        const auto hit=glm::vec3(point-glm::dvec3(origin.x,0.,origin.y));
        auto test=[&](const gen::Placement& p) {
            if (p.fuel || hit.y<p.footing-radius) return;
            const auto* old=fires_.state(c,p.seed);
            if (old && (!blast || !old->house || old->ruined())) return;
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

void Play::incendiaryBurst(glm::dvec3 at) {
    const glm::dvec2 centre(at.x,at.z);
    const auto& land=plan_.island();
    // Disperse burning fuel, never invoke direct demolition. Retain the
    // impact at the actual height of an upper-storey or canopy strike.
    battleImpact(centre,true,false);
    igniteNear(at,6.f);
    if (at.y>land.ground(centre)+4.) particles_.burst(at);
    for (int i=0;i<11;++i) {
        const auto p=centre+std::sqrt(i*9.)*glm::dvec2(std::cos(i*2.4),std::sin(i*2.4));
        const double h=land.ground(p);
        if (h<=land.inlandWaterLevel(p).value_or(0.)) continue;
        firePatches_.push_back({{p.x,h+.22,p.y},fires_.seconds()+14.+(i*7)%11});
    }
}

void Play::updateFires(std::vector<fx::Source>& sources,float dt,bool spectator) {
    if (!spectator) debugEye_.reset();
    std::erase_if(firePatches_,[&](auto& p){return p.end<=fires_.seconds();});
    for (auto& patch:firePatches_) {
        if (glm::distance(debugEye_.value_or(focus_),patch.at)>600.) continue;
        const float strength=std::min(1.,(patch.end-fires_.seconds())*.5);
        sources.push_back({patch.at,{},.6f*strength,1.3f*strength});
    }
    if (!sources.empty() && fires_.seconds()>=nextHeat_) {
        nextHeat_=fires_.seconds()+.5;
        for (const auto& s:sources) if (s.fire>.52f) igniteNear(s.at,1.35f);
    }
    fires_.update(dt,debugEye_.value_or(focus_),particles_,sources,&plan_.island());
    if (fireRevision_!=fires_.revision()) {
        fireRevision_=fires_.revision();
        for (auto& [id,cell]:cells_) if (cell.loaded) applyRuins(cell);
    }
    if (!spectator) updateFireDamage(sources,dt);
    particles_.update(sources,kWind,dt);
}

// Deterministic capture helper. Skip dormant time, then warm the normal
// particle simulation at its usual timestep, leaving gameplay time alone.
void Play::stageFire(double elapsed,glm::dvec3 focus) {
    std::vector<fx::Source> sources;
    const auto warm=std::min(3.,elapsed);
    fires_.update(elapsed-warm,focus,particles_,sources,&plan_.island());
    for (int i=0;i<int(warm*60.);++i) {
        sources.clear();
        fires_.update(1./60.,focus,particles_,sources,&plan_.island());
        particles_.update(sources,kWind,1.f/60.f);
    }
}
