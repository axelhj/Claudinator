#include "play.hpp"

#include "gen/cell.hpp"
#include "gen/craters.hpp"
#include "gen/dugout.hpp"
#include "gen/dugout_cut.hpp"

#include <algorithm>
#include <cmath>

namespace {

bool crosses(const battle::Dugout& d,grid::CellCoord cell,const gen::Placement& p) {
    const auto offset=p.footprint.centre();
    const glm::dvec2 f(p.forward),r(f.y,-f.x);
    const auto centre=grid::cellOrigin(cell)+glm::dvec2(p.centre)+f*double(offset.y)+r*double(offset.x);
    return d.intersects(centre,f,glm::dvec2(p.footprint.size())*.5);
}

}

// Only excavated cells retain the original triangles. A new dig in an
// already loaded street can recreate its surface without replacing any
// unrelated Jolt bodies. Normal streaming hands us the mesh directly.
void Play::rebuildGround(Cell& cell) {
    gen::CellColliders ground;
    ground.cell=cell.cell;
    const auto* damage=fires_.changes(cell.cell);
    const bool dug=damage && !damage->excavations.empty();
    const bool bombed=damage && std::any_of(damage->marks.begin(),damage->marks.end(),
                                          [](const auto& mark){return mark.dropped;});
    if (bombed) {
        // Streaming installs ground before it transfers the building list.
        // Recreate the clean surface each time so repeated hits cannot stack.
        const auto& buildings=cell.loaded ? cell.buildings : gen::planCell(plan_,cell.cell);
        ground.triangles=gen::collisionSurface(plan_,cell.cell,buildings,damage);
        cell.ground.clear();
    } else if (dug) {
        if (cell.ground.empty()) cell.ground=gen::collisionSurface(plan_,cell.cell,cell.buildings);
        ground.triangles=cell.ground;
    } else ground.triangles.swap(cell.ground);
    if (dug) {
        const auto origin=grid::cellOrigin(cell.cell);
        for (auto& d:damage->excavations) {
            gen::cutDugout(ground.triangles,cell.cell,d);
            if (grid::cellAt(d.centre.x,d.centre.z)!=cell.cell) continue;
            const auto first=ground.triangles.size();
            gen::dugoutCollision(ground.triangles,d);
            for (auto i=first;i<ground.triangles.size();++i)
                ground.triangles[i]=glm::vec3(d.world(ground.triangles[i])-glm::dvec3(origin.x,0,origin.y));
        }
    }
    world_.remove(cell.surface);
    cell.surface=world_.addStatic(ground);
}

void Play::excavate(const battle::Dugout& d,bool open,bool newSite) {
    const glm::dvec2 at(d.centre.x,d.centre.z);
    const auto owner=grid::cellAt(at.x,at.y);
    for (int x=owner.x-1;x<=owner.x+1;++x) for (int z=owner.z-1;z<=owner.z+1;++z) {
        const grid::CellCoord coord{x,z};
        const auto offset=at-grid::cellOrigin(coord);
        const auto dist=glm::length(offset-glm::clamp(offset,glm::dvec2(0),glm::dvec2(grid::kCellSize)));
        if (dist>80. || !plan_.bounds().contains(coord)) continue;
        auto found=cells_.find(grid::key(coord));
        auto* loaded=found!=cells_.end() && found->second.loaded ? &found->second : nullptr;
        bool affected=dist<=14.;
        if (newSite) {
            const auto demolish=[&](const auto& buildings) {
                for (auto& p:buildings) if (crosses(d,coord,p)) {
                    affected=true;
                    fires_.demolish(coord,p);
                }
            };
            if (loaded) demolish(loaded->buildings);
            else demolish(gen::planCell(plan_,coord));
        } else if (const auto* prior=fires_.changes(coord)) {
            for (auto& old:prior->excavations) if (old.key==d.key) affected=true;
        }
        if (!affected) continue;
        fires_.excavate(coord,d,open);
        if (!loaded) continue;
        for (auto& [index,bodies]:loaded->rubble) {
            if (bodies.empty() || !crosses(d,coord,loaded->buildings[index])) continue;
            world_.remove(bodies);
            std::erase_if(loaded->bodies,[&](auto id){return std::find(bodies.begin(),bodies.end(),id)!=bodies.end();});
            bodies.clear();
        }
        rebuildGround(*loaded);
        refreshPosts(*loaded);
        applyRuins(*loaded);
    }
}

bool Play::inTrench(const battle::Dugout& d) const {
    if (!player_ || spawnPending_ || driving() || flying() || riding() || boating()) return false;
    const auto p=d.local(player_->position());
    if (p.y>.10f || p.y< -5.2f) return false;
    return (std::abs(p.x)<=10.2f && std::abs(p.z)<1.12f) ||
           (d.shelter && p.y< -1.72f && std::abs(p.x)<3.62f && p.z<1.28f && p.z> -6.f);
}

const battle::Dugout* Play::trench() const {
    if (!player_ || spawnPending_) return nullptr;
    const auto p=player_->position();
    if (auto* cell=fires_.changes(grid::cellAt(p.x,p.z)))
        for (auto& d:cell->excavations) if (inTrench(d)) return &d;
    return nullptr;
}

bool Play::atLadder() const {
    if (climb_ || !onFoot()) return false;
    const auto* d=trench();
    if (!d || !d->shelter || forces_.ladderBusy(d->key)) return false;
    const auto p=d->local(player_->position());
    return p.y< -1.12f && std::abs(p.x)<1.96f && p.z> -1.95f && p.z<.95f;
}

bool Play::useLadder() {
    if (climb_) return true;
    if (!atLadder()) return false;
    const auto& d=*trench();
    const auto at=d.local(player_->position());
    climb_=Climb{d,at,at.y< -3.f};
    return true;
}

bool Play::stepLadder() {
    if (!climb_) {
        // Catch a visitor who walks over the open hatch before a 3 m
        // drop would trigger the fall ragdoll.
        const auto* d=trench();
        if (!d || !d->shelter || !onFoot()) return false;
        const auto p=d->local(player_->position());
        if (p.y> -1.65f || p.y< -2.35f || std::abs(p.x)>.8f || std::abs(p.z)>.8f ||
            player_->velocity().y>=0) return false;
        if (forces_.ladderBusy(d->key)) {
            // Return to the nearest side of the hatch, clear of the guard.
            player_->teleport(d->world({std::copysign(1.33f,p.x),-1.52f,-.46f}));
            return true;
        }
        climb_=Climb{*d,p,false};
    }
    auto& c=*climb_;
    const float t=(c.elapsed+=phys::World::kStep);
    const glm::vec3 top(0,-1.52f,.10f),bottom(0,-4.52f,.10f);
    const auto a=c.up ? bottom : glm::vec3(0,std::min(c.start.y,top.y),.10f);
    const auto b=c.up ? top : bottom;
    const auto end=c.up ? glm::vec3(1.33f,top.y,-.46f) : glm::vec3(0,bottom.y,-1.32f);
    const auto p=t<.42f ? glm::mix(c.start,a,glm::smoothstep(0.f,.42f,t)) :
                 t<2.32f ? glm::mix(a,b,(t-.42f)/1.90f) :
                 glm::mix(b,end,glm::smoothstep(2.32f,2.77f,t));
    player_->teleport(c.pit.world(p));
    if (t>=2.77f) climb_.reset();
    return true;
}
