#include "fire_history.hpp"
#include "forest_fire.hpp"
#include "fences.hpp"

namespace fire {
namespace {
template<class T> std::size_t heap(const std::vector<T>& data) {
    return sizeof(T)*data.capacity();
}
std::size_t heap(const Structure& s) { return heap(s.breaches)+heap(s.broken)+heap(s.extra); }
constexpr std::size_t kEntry=128; // map node, shared owner, allocator overhead
std::size_t standBytes(const std::vector<Trunk>& stand) { return kEntry+heap(stand); }
}

std::size_t History::Page::bytes() const {
    const auto& d=state.damage;
    auto size=kEntry+sizeof(Page)+heap(houses)+heap(embers)+heap(panels)+heap(state.panels)+heap(state.glass)
        +heap(d.buildings)+heap(d.trees)+heap(d.charTimes)+heap(d.uprooted)+heap(d.marks)+heap(d.burntFences)+heap(d.excavations);
    for (const auto& w:state.glass) size+=heap(w.panes);
    for (const auto& b:d.buildings) size+=heap(b);
    for (const auto& b:houses) size+=heap(b.view)+heap(b.vents)+heap(b.levels);
    return size;
}

History::History(const town::RegionFrame& frame,const town::Plan* plan) : plan_(plan),frame_(frame) {}

std::vector<Snapshot> Scene::takeUpdates() {
    std::vector<Snapshot> out;
    out.reserve(dirty_.size());
    for (auto id:dirty_) {
        if (const auto it=changes_.find(id);it!=changes_.end()) out.push_back(std::make_shared<const Cell>(it->second));
        else {
            auto drop=std::make_shared<Cell>();
            drop->coord={int(std::uint32_t(id>>32)),int(std::uint32_t(id))};
            drop->unloaded=true;
            out.push_back(std::move(drop));
        }
    }
    dirty_.clear();
    queued_.clear();
    return out;
}
std::vector<grid::CellCoord> History::activeCells() const {
    std::vector<grid::CellCoord> result;
    for (const auto& [key,ref]:pages_)
        if (key.first==frame_.id && !ref->settled()) result.push_back(ref->state.damage.coord);
    return result;
}

History::Report History::report() const {
    auto r=stats_;
    r.bytes=bytes_;
    r.cells=std::count_if(pages_.begin(),pages_.end(),[](auto& p){return !p.second->settled();});
    return r;
}

void History::set(Key key,Ref page) {
    auto it=pages_.find(key);
    if (it!=pages_.end()) bytes_-=it->second->bytes();
    if (page) {
        bytes_+=page->bytes();
        pages_[key]=std::move(page);
    } else if (it!=pages_.end()) pages_.erase(it);
}

void History::remember(Key key,Roots roots) {
    if (!roots || roots_.contains(key) || bytes_+standBytes(*roots)>kMemory) return;
    bytes_+=standBytes(*roots);
    roots_.emplace(key,std::move(roots));
}

void History::prune() {
    // Only the streaming atlas can regenerate a grove in a different
    // region. Reference worlds still rely on the saved stands there.
    std::array<bool,town::kRegionCount> retain{};
    for (const auto& [key,page]:pages_)
        if (!frame_.streaming && (!plan_ || key.first!=frame_.id) && !page->embers.empty()) retain[key.first]=true;
    std::erase_if(roots_,[&](const auto& item) {
        const auto [region,id]=item.first;
        if (retain[region] && bytes_<=kMemory) return false;
        const auto x=int(std::uint32_t(id>>32)),z=int(std::uint32_t(id));
        if (bytes_<=kMemory) for (int j=z-1;j<=z+1;++j) for (int i=x-1;i<=x+1;++i) {
            const auto it=pages_.find({region,grid::key({i,j})});
            if (it!=pages_.end() && !it->second->embers.empty()) return false;
        }
        bytes_-=standBytes(*item.second);
        return true;
    });
}

void History::restore(std::vector<saves::Stand> stands) {
    for (auto& s:stands)
        remember({frame_.id,grid::key(s.cell)},std::make_shared<std::vector<Trunk>>(std::move(s.roots)));
}

History::Group History::index(saves::Region& r,std::vector<saves::Cell>& cells) {
    Group group;
    auto find=[&](grid::CellCoord c) -> Page& {
        auto& ptr=group[grid::key(c)];
        if (!ptr) {
            ptr=std::make_shared<Page>();
            ptr->state.damage.coord=c;
            ptr->time=r.fireTime;
        }
        return *ptr;
    };
    for (auto& cell:cells) find(cell.damage.coord).state=std::move(cell);
    for (auto& b:r.fires) find(b.cell).houses.push_back(std::move(b));
    for (auto& e:r.embers) find(e.tree.cell).embers.push_back(e);
    for (auto& f:r.burning) find(f.cell).panels.push_back(f);
    return group;
}

void History::resume(std::vector<saves::Patch> patches) {
    for (auto& patch:patches) {
        const auto id=patch.id;
        if (id==frame_.id || id>=remote_.size()) continue;
        auto& r=patch.region;
        auto& state=remote_[id];
        state.clock=r.fireTime;
        state.battles=std::move(r.battles);
        state.layout=patch.fingerprint;
        auto group=index(r,patch.cells);
        std::size_t need=0;
        for (const auto& [key,p]:group) need+=p->bytes();
        // Keep a region intact on disk if there isn't room to resume all
        // its fires. Never rewrite just a prefix of that region's record.
        if (need+bytes_>kMemory) continue;
        state.dirty=patch.caughtUp;
        for (auto& [key,p]:group) set({id,key},std::move(p));
        for (auto& stand:r.stands)
            remember({id,grid::key(stand.cell)},std::make_shared<std::vector<Trunk>>(std::move(stand.roots)));
    }
}

bool History::close(grid::CellCoord c,const Scene& scene) const {
    const auto q=focus_-grid::cellOrigin(c);
    return scene.grove(c) || glm::distance(q,glm::clamp(q,glm::dvec2(0.),glm::dvec2(grid::kCellSize)))<=430.;
}

void History::wake(Key key,Scene& scene,phys::Fences* fences) {
    auto it=pages_.find(key);
    if (it==pages_.end()) return;
    const auto& p=*it->second;
    const auto cell=p.state.damage.coord;
    if (auto roots=roots_.find(key);roots!=roots_.end() && !scene.hasGrove(cell))
        scene.groves_[key.second]={*roots->second,false};
    const auto* damage=scene.changes(cell);
    for (const auto& b:p.houses) {
        const auto* structure=scene.state(cell,b.view.seed);
        if (!structure || b.slot>structure->extra.size() || (structure->ruined() && b.collapse<0.)) continue;
        const auto existing=std::any_of(scene.buildings_.begin(),scene.buildings_.end(),[&](auto& live) {
            return live.cell==cell && b.view.seed==live.view.seed && b.slot==live.slot;
        });
        if (!existing) scene.buildings_.push_back(b);
    }
    for (const auto& e:p.embers) {
        if (damage && damage->missing(e.tree.trunk.base)) continue;
        if ((e.next&3u)<2 && damage && std::any_of(damage->trees.begin(),damage->trees.end(),
            [&](const Trunk& t){return t.base==e.tree.trunk.base;})) continue;
        if (scene.litTrees_.insert(rootKey(e.tree)).second) scene.embers_.push_back(e);
    }
    if (fences) for (const auto& f:p.panels) {
        const float age=f.age+float(std::max(0.,scene.seconds()-p.time));
        fences->burning_.push_back({f.cell,f.index,f.local,f.at,age,f.duration});
    }
    set(key,{});
}

void History::sync(Scene& scene,phys::Fences* fences) {
    const auto id=frame_.id;
    const auto centre=grid::cellAt(focus_.x,focus_.y);
    if (scene.litTrees_.size()!=scene.embers_.size()) {
        scene.litTrees_.clear();
        for (const auto& e:scene.embers_) scene.litTrees_.insert(rootKey(e.tree));
    }
    // A missile or a newly loaded cell outranks a result in flight. Compare
    // immutable page identities again on delivery to avoid any stale write.
    const auto burning=fences ? fences->burning_.size() : 0;
    for (auto key:scene.touched_) wake({id,key},scene,fences);
    scene.touched_.clear();
    for (int j=-2;j<=2;++j) for (int i=-2;i<=2;++i) {
        const grid::CellCoord c{centre.x+i,centre.z+j};
        if (close(c,scene)) wake({id,grid::key(c)},scene,fences);
    }
    // Resolve finished panels through the live path, including any
    // newly streamed collider. This can add entries to touched_.
    if (fences && fences->burning_.size()!=burning) fences->updateFire(0.f,scene);
    std::map<std::uint64_t,std::shared_ptr<Page>> sleeping;
    std::unordered_set<std::uint64_t> falling;
    for (auto& event:scene.falling_) falling.insert(grid::key(event.cell));
    auto page=[&](grid::CellCoord c) -> Page* {
        const auto key=grid::key(c);
        if (close(c,scene) || falling.contains(key) || bytes_>=kMemory) return nullptr;
        auto& p=sleeping[key];
        if (!p) {
            p=std::make_shared<Page>();
            p->time=scene.seconds();
            if (auto* d=scene.changes(c)) p->state.damage=*d;
            else p->state.damage.coord=c;
        }
        return p.get();
    };
    std::erase_if(scene.buildings_,[&](Building& b) {
        auto* p=page(b.cell);
        if (p) p->houses.push_back(std::move(b));
        return p!=nullptr;
    });
    std::erase_if(scene.embers_,[&](Ember& e) {
        auto* p=page(e.tree.cell);
        if (p) {
            p->embers.push_back(e);
            scene.litTrees_.erase(rootKey(e.tree));
        }
        return p!=nullptr;
    });
    if (fences) std::erase_if(fences->burning_,[&](auto& f) {
        auto* p=page(f.cell);
        if (p) p->panels.push_back({f.cell,std::uint32_t(f.index),f.local,f.at,f.age,f.duration});
        return p!=nullptr;
    });
    for (auto& [key,p]:sleeping) set({id,key},std::move(p));
    std::erase_if(scene.groves_,[&](const auto& entry) {
        if (entry.second.loaded) return false;
        const auto key=entry.first;
        const grid::CellCoord c{int(std::uint32_t(key>>32)),int(std::uint32_t(key))};
        if (close(c,scene)) return false;
        remember({id,key},std::make_shared<std::vector<Trunk>>(entry.second.roots));
        return true;
    });
    scene.indexed_=!pages_.empty();
}

}
