#include "play.hpp"
#include "gen/ruins.hpp"
#include "gen/roof_damage.hpp"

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
        const bool remains=gen::useRemains(p,*damage);
        if (!damage->breaches.empty() && gen::hasInterior(p))
            shotPanes_[grid::key(cell.cell)].try_emplace(p.seed);
        if (bodies.empty()) {
            auto prior=cell.shells.find(k);
            if (prior==cell.shells.end() || damage->stage==prior->second.stage) continue;
            bodies=std::move(prior->second.bodies);
            cell.shells.erase(k);
        }
        if (interior_ && interior_->cell==cell.cell && interior_->plan.seed==p.seed) {
            if (remains) closeInterior();
            else if (fires_.shatter(interior_->plan,cell.cell)) rebuildInterior(interior_->floor);
        }
        if (outsideRoom_ && outsideRoom_->cell==cell.cell && outsideRoom_->plan.seed==p.seed &&
            (remains || fires_.shatter(outsideRoom_->plan,cell.cell))) closeInterior();
        // Replace the coarse roof in a loaded cell immediately and on
        // reload. Entering a room suspends its shell, so swap the saved
        // body IDs too, without making the replacement solid indoors.
        const auto count=std::count_if(damage->breaches.begin(),damage->breaches.end(),
                                       [](const auto& b){return b.roof;});
        if (!remains && count && cell.debris[k].roofCuts!=std::size_t(count)) {
            auto& seen=cell.debris[k].roofCuts;
            auto parts=gen::buildingBoxes(p);
            // showroomBoxes always appends the two panes to the intact
            // solids. syncGlass owns their IDs, including already broken panes.
            const auto panes=std::size(cell.glass);
            if (p.dealership() && parts.size()>panes) parts.resize(parts.size()-panes);
            if (!seen && p.type!=gen::BuildingType::HighRise && parts.size()>1) {
                auto& extra=cell.extras[k];
                const auto n=std::min(parts.size()-1,extra.size());
                bodies.insert(bodies.end(),extra.begin(),extra.begin()+n);
                extra.erase(extra.begin(),extra.begin()+n);
            }
            const bool inside=interior_ && interior_->cell==cell.cell && interior_->plan.seed==p.seed;
            if (inside) for (auto id:interior_->replaced)
                world_.bodies().AddBody(id,JPH::EActivation::DontActivate);
            world_.remove(bodies);
            std::erase_if(cell.bodies,[&](auto id){return std::find(bodies.begin(),bodies.end(),id)!=bodies.end();});
            bodies=world_.addStatic(gen::roof::colliders(cell.cell,p,*damage,parts));
            cell.bodies.insert(cell.bodies.end(),bodies.begin(),bodies.end());
            if (inside) {
                interior_->replaced=bodies;
                for (auto id:bodies) world_.bodies().RemoveBody(id);
            }
            seen=std::size_t(count);
        }
        // Keep this independent of the building shell. Entering the lobby
        // removes the shell from Jolt, but must not remove the street debris.
        if (damage->steel && !damage->industrial && !p.dealership() &&
            (!damage->breaches.empty() || cell.debris.contains(k))) {
            auto& pile=cell.debris[k];
            const auto cuts=remains ? 0u : damage->settled();
            if (cuts!=pile.cuts) {
                world_.remove(pile.bodies);
                for (auto id:pile.bodies) std::erase(cell.bodies,id);
                pile.bodies.clear();
                pile.cuts=cuts;
                if (cuts) {
                    const auto plan=gen::interiorPlan(p,{});
                    if (plan) {
                        gen::CellColliders debris;
                        debris.cell=cell.cell;
                        gen::rubbleWall(nullptr,&debris,p,*damage,*plan,2,&plan_.island(),grid::cellOrigin(cell.cell));
                        pile.bodies=world_.addStatic(debris);
                        cell.bodies.insert(cell.bodies.end(),pile.bodies.begin(),pile.bodies.end());
                    }
                }
            }
        }
        if (!remains) continue;
        if (lobby_ && lobby_->seed==p.seed) {
            lobby_.reset();
            lobbyBlend_=0.f;
            if (!interior_ && !outsideRoom_) residents_.clear();
        }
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
        else cell.shells.emplace(k,Cell::Remains{damage->stage,ids});
        cell.bodies.insert(cell.bodies.end(),ids.begin(),ids.end());
    }
}
