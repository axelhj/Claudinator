#include "save_game.hpp"
#include "play.hpp"

#include <cstdio>

bool WorldSave::valid(const town::Plan& plan,std::span<const saves::Cell> cells) {
    for (const auto& cell:cells) {
        const auto coord=cell.damage.coord;
        if (std::abs(double(coord.x))>plan.bounds().halfCells.x+2. ||
            std::abs(double(coord.z))>plan.bounds().halfCells.y+2.) return false;
        for (const auto& p:cell.panels) if (std::abs(glm::length(p.rotation)-1.f)>.002f) return false;
        for (const auto& w:cell.glass) if (w.panes.size()>gen::kMaxBrokenPanes) return false;
    }
    return true;
}

void WorldSave::install(std::span<saves::Cell> cells) {
    auto& scene=play_.fires_;
    auto& fences=play_.fences_;
    for (auto& cell:cells) {
        const auto id=grid::key(cell.damage.coord);
        if (scene.changes_.contains(id) || scene.saveDirty_.contains(id)) continue;
        index_.loaded(cell);
        if (cell.modified) scene.saveDirty_.insert(id);
        scene.changes_[id]=std::move(cell.damage);
        if (scene.queued_.insert(id).second) scene.dirty_.push_back(id);
        for (auto& w:cell.glass) play_.shotPanes_[id][w.seed]=std::move(w.panes);
        for (const auto& p:cell.panels) {
            const auto q=p.rotation;
            fences.fallen_[id].push_back({p.index,p.rest,phys::toJoltPos(p.at),JPH::Quat(q.x,q.y,q.z,q.w),
                                          phys::toJolt(p.linear),phys::toJolt(p.angular),p.active});
        }
    }
    if (!cells.empty()) ++scene.revision_;
}

void WorldSave::accept(std::optional<std::vector<saves::Cell>> cells) {
    if (cells && valid(play_.plan_,*cells)) {
        install(*cells);
        return;
    }
    // Never let a visit with missing or corrupted damage replace that data.
    enabled_=false;
    std::fprintf(stderr,"Could not load nearby damage. Saving disabled for this visit.\n");
}

void WorldSave::visit(glm::dvec2 at) {
    if (!enabled_) return;
    if (incoming_.valid()) accept(incoming_.get());
    index_.focus=at;
    if (enabled_ && index_.sleeping()) {
        const auto cells=index_.nearby(at);
        if (!cells.empty()) accept(saves::fetch(location_,cells));
    }
    prune(at);
}

void WorldSave::maintain(glm::dvec2 at) {
    if (incoming_.valid() && incoming_.wait_for(std::chrono::seconds(0))==std::future_status::ready)
        accept(incoming_.get());
    if (index_.sleeping() && !incoming_.valid() && glm::distance(index_.focus,at)>512.) {
        index_.focus=at;
        auto cells=index_.nearby(at);
        if (!cells.empty())
            incoming_=std::async(std::launch::async,[l=location_,cells=std::move(cells)] {
                return saves::fetch(l,cells);
            });
    }
    if (!writer_.valid() && index_.full() && play_.fires_.seconds()>=nextPrune_) {
        prune(at);
        nextPrune_=play_.fires_.seconds()+10.;
    }
}

void WorldSave::prune(glm::dvec2 at) {
    if (!enabled_ || !loaded_ || !index_.full() || writer_.valid() || recovered_) return;
    auto& scene=play_.fires_;
    auto& fences=play_.fences_;
    // Reclaim only settled, successfully written records. Fire can spread
    // well beyond visible cells and must see prior damage along its route.
    saves::FireReserve hot;
    for (auto c:history_.activeCells()) hot.protect(c);
    for (const auto& e:scene.embers_) hot.protect(e.tree.cell);
    for (const auto& b:scene.buildings_) hot.protect(b.cell);
    for (const auto& panel:fences.burning_) hot.protect(panel.cell);
    std::unordered_set<std::uint64_t> removed(fences.unloadedDamage_.begin(),fences.unloadedDamage_.end());
    for (const auto& falling:scene.falling_) removed.insert(grid::key(falling.cell));
    const auto pinned=[&](auto key,auto c) {
        return scene.saveDirty_.contains(key) || scene.groves_.contains(key) ||
            fences.cells_.contains(key) || removed.contains(key) || hot.contains(c);
    };
    const auto far=index_.excess(at,pinned);
    for (auto c:far) {
        const auto key=grid::key(c);
        index_.park(c);
        scene.changes_.erase(key);
        if (scene.queued_.insert(key).second) scene.dirty_.push_back(key);
        play_.shotPanes_.erase(key);
        fences.fallen_.erase(key);
    }
    if (!far.empty()) ++scene.revision_;
}
