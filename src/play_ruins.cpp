#include "play.hpp"
#include "gen/ruins.hpp"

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
        // The same nearest-shell selection handles shot windows and blown-out
        // bays. Rebuild this index on stream-in, including a restored world.
        if (!damage->breaches.empty() && gen::hasInterior(p))
            shotPanes_[grid::key(cell.cell)].try_emplace(p.seed);
        if (bodies.empty()) {
            auto prior=cell.shells.find(k);
            if (prior==cell.shells.end() || damage->stage==prior->second.stage) continue;
            bodies=std::move(prior->second.bodies);
            cell.shells.erase(k);
        }
        if (interior_ && interior_->cell==cell.cell && interior_->plan.seed==p.seed) {
            if (damage->ruined()) closeInterior();
            else if (fires_.shatter(interior_->plan,cell.cell)) rebuildInterior(interior_->floor);
        }
        if (outsideRoom_ && outsideRoom_->cell==cell.cell && outsideRoom_->plan.seed==p.seed &&
            (damage->ruined() || fires_.shatter(outsideRoom_->plan,cell.cell))) closeInterior();
        // Keep this independent of the building shell. Entering the lobby
        // removes the shell from Jolt, but must not remove the street debris.
        if (damage->steel && !damage->industrial && !p.dealership() &&
            (!damage->breaches.empty() || cell.debris.contains(k))) {
            auto& pile=cell.debris[k];
            const auto cuts=damage->ruined() ? 0u : damage->settled();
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
        else cell.shells.emplace(k,Cell::Remains{damage->stage,ids});
        cell.bodies.insert(cell.bodies.end(),ids.begin(),ids.end());
    }
}
