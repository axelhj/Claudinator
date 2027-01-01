#include "fire_panels.hpp"
#include "demolition_mass.hpp"
#include "tree_fire.hpp"
#include "forest_fire.hpp"
#include "fire_scars.hpp"
#include "gen/colliders.hpp"
#include "gen/showroom.hpp"
#include "gen/forecourt.hpp"
#include "mesh.hpp"
#include <cmath>
namespace fire {
namespace {
glm::dvec3 offset(grid::CellCoord cell) {
    const auto o=grid::cellOrigin(cell);
    return {o.x,0.,o.y};
}
glm::vec3 rotate(glm::vec2 f,glm::vec3 q) {
    return {f.y*q.x+f.x*q.z,q.y,f.y*q.z-f.x*q.x};
}
void windows(Building& b,const gen::Placement& p) {
    std::vector<Vertex> mesh;
    MeshBuilder m(mesh);
    if (p.dealership()) {
        for (int i:{0,1}) {
            const auto centre=gen::paneCentre(p,i);
            b.vents.push_back({centre,{0,0,1},glm::distance(centre,b.view.hit)});
        }
        return;
    }
    if (p.fuel) gen::drawForecourt(m,p,0);
    else gen::generateBuilding(m,p.model(),0);
    std::vector<Pane> panes;
    for (std::size_t i=0;i+2<mesh.size();i+=3) {
        const auto& v=mesh[i];
        // At street level the breakable shop panes use the transparent
        // vehicle-glass material and keep their original window ID.
        const bool shop=p.outline.angular() && v.windowId && v.material==unsigned(Material::CarGlass);
        if ((!shop && v.material!=unsigned(Material::Glass)) || std::abs(v.normal.y)>.2f) continue;
        const auto a=mesh[i+1].pos, c=mesh[i+2].pos;
        const auto mid=(glm::min(v.pos,glm::min(a,c))+glm::max(v.pos,glm::max(a,c)))*.5f;
        const float d=glm::distance(mid,b.view.hit);
        if (!b.view.house && (mid.y<b.view.bottom || mid.y>b.nextFloor || d>13.f)) continue;
        if (glm::length(glm::cross(a-v.pos,c-v.pos))<.09f) continue;
        panes.push_back({mid,v.normal,d});
    }
    std::sort(panes.begin(),panes.end(),[](auto& a,auto& c){ return a.distance<c.distance; });
    for (const auto& pane:panes) {
        if (std::none_of(b.vents.begin(),b.vents.end(),[&](auto& other) {
                return glm::distance(other.centre,pane.centre)<1.4f;
            })) b.vents.push_back(pane);
        if (b.vents.size()==gen::kMaxBrokenPanes) break;
    }
}
template<class Fn> void nearby(glm::dvec3 at,double r,Fn visit) {
    const auto lo=grid::cellAt(at.x-r,at.z-r),hi=grid::cellAt(at.x+r,at.z+r);
    for (int z=lo.z-1;z<=hi.z+1;++z)
        for (int x=lo.x-1;x<=hi.x+1;++x) visit(grid::CellCoord{x,z});
}
}
glm::dvec3 Building::world(glm::vec3 q) const { return origin+glm::dvec3(rotate(front,q)); }
Building ignite(const gen::Placement& p,grid::CellCoord cell,glm::dvec3 at,double now,bool findWindows) {
    Building b{};
    b.start=now;
    b.cell=cell;
    b.origin=offset(cell)+glm::dvec3(p.centre.x,p.base,p.centre.y);
    b.front=p.forward;
    b.outline=p.outline;
    auto& s=b.view;
    s.seed=p.seed;
    s.hit=rotate({-b.front.x,b.front.y},glm::vec3(at-b.origin));
    s.house=p.type==gen::BuildingType::Victorian || p.type==gen::BuildingType::Villa ||
            p.type==gen::BuildingType::Barn || p.type==gen::BuildingType::Shed;
    s.bottom=std::max(0.f,std::floor(s.hit.y/3.5f)*3.5f);
    b.nextFloor=s.top=s.bottom+3.5f;
    if (const auto plan=gen::interiorPlan(p,grid::cellOrigin(cell)); plan && !plan->floors.empty()) {
        s.house=s.house || (plan->use==gen::InteriorUse::House && !p.apartments);
        s.floors=int(plan->floors.size());
        const auto level=std::size_t(plan->floorAt(s.hit.y));
        s.bottom=plan->floors[level].base;
        s.top=plan->floors[level].top;
        const bool climbs=s.house && level+1<plan->floors.size();
        b.nextFloor=climbs ? plan->floors[level+1].top : s.top;
        for (const auto& f:plan->floors)
            if (s.house || (f.base>=s.bottom && f.top<=b.nextFloor))
                b.levels.push_back({f.bounds,f.base,f.top});
        if (plan->hall && plan->hall->officeFace>=0)
            b.levels.push_back({plan->hall->bounds,0.f,plan->hall->height});
    }
    using T=gen::BuildingType;
    b.timber=debris::timberShell(p);
    s.industrial=p.type==T::Warehouse || p.type==T::Flex;
    const auto size=p.footprint.size();
    const bool frame=s.industrial || p.type==T::Office || p.type==T::HighRise ||
                     p.type==T::Civic || p.type==T::Loft || p.dealership();
    s.steel=frame && !s.house && (s.floors>1 || size.x*size.y>=115.f);
    if (!s.steel) s.damage.capacityJ=StructuralDamage::capacity(size.x*size.y,s.floors,
        s.house && p.type!=T::Barn && p.type!=T::Shed);
    if (p.dealership()) {
        s.bottom=0.f;
        s.top=b.nextFloor=gen::kShowHeight;
    }
    if (b.levels.empty()) b.levels.push_back({p.footprint,s.bottom,s.top});
    if (p.type==gen::BuildingType::Shed && !p.model().shed.garage && rng::hash(p.seed,0x6A50)%2) {
        b.bottleDelay=40.+rng::hash(p.seed,0x6A51)%51;
        const auto c=p.footprint.centre();
        b.bottle={c.x,.53f,c.y};
    }
    b.catches=s.house && rng::hash(p.seed,0xF1AE)%10<7;
    b.falls=b.catches;
    if (s.house) b.nextFloor=200;
    b.extent=s.house ? 200.f : 11.f;
    s.radius=2.8f;
    if (findWindows) windows(b,p);
    return b;
}
bool Building::advance(double now) {
    const auto age=now-start;
    const auto previous=view.stage;
    if (bottleDelay && age>=bottleDelay) { collapse=start+bottleDelay; view.damage.hit(view.damage.capacityJ); }
    if (collapse>=0.) {
        const double elapsed=now-collapse;
        view.stage=std::max(view.stage,Stage::Collapsed);
        if (view.damage.levelled() && elapsed>=3.2) view.stage=Stage::Rubble;
        else if (view.damage.wallsGone() && elapsed>=1.2) view.stage=Stage::Shell;
        if (view.stage==Stage::Rubble || !view.damage.wallsGone() ||
            (view.stage==Stage::Shell && !view.damage.levelled())) collapse=-1.;
        return previous!=view.stage;
    }
    if (view.house) view.damage.burn(catches ? age : std::min(age,180.));
    if (falls && (view.damage.roofGone() || age>=kRoofBurnSeconds)) view.stage=Stage::Collapsed;
    else if (age>=kRoofBurnSeconds || (!catches && age>=180.)) view.stage=Stage::Scorched;
    else if (age>=kVentAge) view.stage=Stage::Vented;
    else if (age>=35.) view.stage=Stage::Spread;
    else if (age>=15.) view.stage=Stage::Room;
    if (age>=kVentAge) {
        if (view.house) view.bottom=-20;
        view.top=nextFloor;
        view.radius=extent;
    } else if (age>=35.) view.radius=std::min(11.f,extent);
    else if (age>=15.) view.radius=std::min(6.5f,extent);
    return previous!=view.stage;
}
glm::dvec3 Tree::at() const { return offset(cell)+glm::dvec3(trunk.base); }
const Cell* Scene::changes(grid::CellCoord c) const {
    auto it=changes_.find(grid::key(c));
    return it==changes_.end() ? nullptr : &it->second;
}
const Structure* Scene::state(grid::CellCoord c,std::uint64_t seed) const {
    const auto* cell=changes(c);
    return cell ? cell->find(seed) : nullptr;
}
Cell& Scene::edit(grid::CellCoord c) {
    changed(c);
    const auto id=grid::key(c);
    if (queued_.insert(id).second) dirty_.push_back(id);
    Cell& cell=changes_[id];
    cell.coord=c;
    return cell;
}
void Scene::burnFence(grid::CellCoord cell,glm::vec2 midpoint) {
    if (const auto* old=changes(cell);old && old->burntFence(midpoint)) return;
    edit(cell).burntFences.push_back(midpoint);
    ++revision_;
}
void Scene::breakDisplay(grid::CellCoord cell,int pane) {
    const auto bit=1u<<pane;
    if (const auto* old=changes(cell);old && (old->showroomGlass&bit)) return;
    edit(cell).showroomGlass|=bit;
    ++revision_;
}
void Scene::publish(const Building& b) {
    ++revision_;
    auto& cell=edit(b.cell);
    const auto& view=b.view;
    auto it=std::find_if(cell.buildings.begin(),cell.buildings.end(),[&](const auto& old) {
        return old.seed==view.seed;
    });
    const auto previous=it==cell.buildings.end() ? 0u : it->breaches.size();
    const auto prior=it==cell.buildings.end() ? StructuralDamage{} : it->damage;
    if (it==cell.buildings.end()) it=cell.buildings.insert(it,view);
    else if (view.ruined()) *it=view;
    else if (!b.slot) static_cast<BurnArea&>(*it)=view;
    else if (b.slot>it->extra.size()) {
        it->extra.push_back(view);
        it->breaches.insert(it->breaches.end(),view.breaches.begin(),view.breaches.end());
    }
    else it->extra[b.slot-1]=view;
    it->damage.retain(prior); it->damage.retain(view.damage);
    for (auto i=previous;i<it->breaches.size();++i) drop(b,*it,i,now_);
    if (view.stage<Stage::Vented || view.ruined() || panelFloor(view) || !view.breaches.empty()) return;
    for (const auto& pane:b.vents) if (view.affected(pane.centre)) {
        const auto glass=pane.centre-pane.normal*.03f;
        if (it->broken.size()>=gen::kMaxBrokenPanes) break;
        if (std::find(it->broken.begin(),it->broken.end(),glass)==it->broken.end()) it->broken.push_back(glass);
    }
}
bool Scene::shatter(gen::InteriorPlan& plan,grid::CellCoord c) const {
    const auto* s=state(c,plan.seed);
    if (!s || s->ruined()) return false;
    const bool changed=plan.breaches.size()!=s->breaches.size();
    if (changed) plan.breaches=s->breaches;
    const auto count=plan.broken.size();
    for (auto opening:s->broken) plan.breakWindow(plan.world(opening));
    return changed || plan.broken.size()!=count;
}
void Scene::load(grid::CellCoord c,std::vector<Trunk> trees) {
    if (const auto* d=changes(c);d && d->burntPatches && !trees.empty()) expandScars(edit(c),trees);
    groves_[grid::key(c)]={std::move(trees),true};
    if (indexed_) touched_.insert(grid::key(c));
}
void Scene::unload(grid::CellCoord c) {
    auto it=groves_.find(grid::key(c));
    if (it==groves_.end()) return;
    if (embers_.empty()) groves_.erase(it);
    else {
        const auto o=grid::cellOrigin(c);
        const bool nearFire=std::any_of(embers_.begin(),embers_.end(),[&](const auto& e) {
            const auto at=e.tree.at();
            const auto q=glm::dvec2(at.x,at.z)-o;
            return glm::distance(q,glm::clamp(q,glm::dvec2(0.),glm::dvec2(grid::kCellSize)))<kSpotReach+4.;
        });
        if (nearFire) it->second.loaded=false;
        else groves_.erase(it);
    }
}
void Scene::light(const Tree& t) { kindle({t,now_,0,0,{},-10.,winter}); }
void Scene::kindle(const Ember& ignition) {
    const auto& t=ignition.tree;
    if (const auto* cell=changes(t.cell)) {
        if (cell->missing(t.trunk.base) || cell->scorched(t.trunk.base)) return;
        for (const auto& other:cell->trees) if (t.trunk.base==other.base) return;
    }
    if (litTrees_.size()!=embers_.size()) {
        litTrees_.clear();
        for (const auto& e:embers_) litTrees_.insert(rootKey(e.tree));
    }
    if (!litTrees_.insert(rootKey(t)).second) return;
    embers_.push_back(ignition);
    if (indexed_) touched_.insert(grid::key(t.cell));
}
void Scene::heat(glm::dvec3 at,double r) { flame(at,at,r); }
void Scene::flame(glm::dvec3 start,glm::dvec3 end,double reach) {
    const TreeFlame stream{end-start,reach,glm::distance(start,end)};
    nearby((start+end)*.5,stream.length*.5+stream.width(stream.length),[&](auto c){
        const auto it=groves_.find(grid::key(c));
        if (it==groves_.end()) return;
        for (const auto& trunk:it->second.roots) {
            const Tree t{c,trunk};
            const auto hit=stream.contact(start-t.at(),trunk);
            if (!hit) continue;
            light(t);
            if (!stream.jet()) continue;
            for (auto& e:embers_) if (e.tree.cell==c && e.tree.trunk.base==trunk.base) {
                e.contact=*hit;
                e.lastJet=now_;
                break;
            }
        }
    });
}
void Scene::spread(const Ember& e,Transfer pass,const terrain::Island* ground) {
    const auto root=e.tree.at();
    const auto reach=transferRadius(pass);
    nearby(root,reach,[&](auto c) {
        const auto it=groves_.find(grid::key(c));
        if (it==groves_.end()) return;
        const auto origin=grid::cellOrigin(c);
        const auto local=glm::dvec2(root.x,root.z)-origin;
        auto& grove=it->second;
        grove.neighbours.each(grove.roots,local,reach,now_,[&](const Trunk& trunk) {
            if (!inEnvelope(local,e.tree.trunk.crown,trunk,pass)) return false;
            const Tree target{c,trunk};
            if (litTrees_.contains(rootKey(target))) return true;
            if (!transfers(e.tree,target,pass,ground)) return false;
            const auto next=propagate(e,target,pass);
            if (!next) return false;
            kindle(*next);
            return true;
        });
    });
}
void Scene::update(double dt,glm::dvec3 focus,fx::Particles& particles,std::vector<fx::Source>& out,
                   const terrain::Island* ground) {
    now_+=dt;
    land(focus,dt<1. ? &particles : nullptr);
    for (auto& b:buildings_) {
        if (b.slot && state(b.cell,b.view.seed)->ruined()) { b.view.stage=Stage::Rubble; continue; }
        if (!b.view.steel) b.view.damage.retain(state(b.cell,b.view.seed)->damage);
        const auto distance=glm::distance(focus,b.world(b.view.hit));
        const bool visible=distance<420.;
        if (std::exchange(b.burst,false) && distance<900. && dt<1.) {
            if (b.view.ruined()) b.collapseDust(particles);
            else if (!b.view.breaches.empty()) b.fragments(particles,b.view.breaches.front());
        }
        if (std::exchange(b.floorBurst,false) && distance<900. && dt<1. && !b.levels.empty()) {
            const auto& floor=b.levels.front();
            for (const auto& [face,width]:gen::parcel::walls(floor.bounds,b.outline,floor.base))
                particles.wallDebris(b.world(face.at(width*.5f,.3f)),rotate(b.front,face.out),width,1.8f,b.origin.y,0.f);
        }
        if (panelFloor(b.view)) erode(b,dt,distance<900. ? &particles : nullptr);
        const bool inside=b.view.radius==0.f && now_>=b.start;
        if (inside) b.view.radius=2.8f;
        const auto previous=b.view.stage;
        const bool stageChanged=b.advance(now_);
        if (!stageChanged && !inside && b.view.house && b.view.damage.heatJ>0.f) {
            auto& cell=changes_.at(grid::key(b.cell));
            for (auto& s:cell.buildings) if (s.seed==b.view.seed && s.damage.heatJ<b.view.damage.heatJ) {
                s.damage.heatJ=b.view.damage.heatJ;
                changed(b.cell);
                break;
            }
        }
        if (stageChanged || inside) {
            if (stageChanged && b.view.ruined() && visible && dt<1.) b.collapseDust(particles,previous);
            if (b.view.ruined() && b.bottleDelay) {
                bottleBlasts_.push_back(b.world(b.bottle));
                b.bottleDelay=0.;
            }
            const auto* damage=state(b.cell,b.view.seed);
            const auto old=damage->broken.size();
            publish(b);
            if (visible && b.view.stage==Stage::Vented && damage->broken.size()>old)
                for (auto& pane:b.vents) {
                    const auto& glass=damage->broken;
                    if (std::find(glass.begin()+old,glass.end(),pane.centre-pane.normal*.03f)!=glass.end())
                        particles.shatter(b.world(pane.centre),rotate(b.front,pane.normal));
                }
        }
    }
    for (const auto& b:buildings_) {
        if (!b.view.burning() || b.view.radius<=0.f) continue;
        const auto& damage=*state(b.cell,b.view.seed);
        if (b.view.steel && slabGone(damage.breaches,b.view.bottom)) continue;
        const auto count=out.size();
        b.indoorSources(out,focus,now_);
        if (count==out.size() && b.view.stage==Stage::Vented && glm::distance(focus,b.world(b.view.hit))<420.)
            exposedRooms(b,damage,out,focus,now_);
    }
    for (const auto& b:buildings_) {
        if (glm::distance(focus,b.world(b.view.hit))<420.) b.sources(out,now_);
    }
    std::erase_if(buildings_,[](auto& b){ return !b.view.burning() && b.collapse<0.; });
    // Keep a small allowance for fresh jet contacts even in a forest
    // already filling the particle budget. The main burn climbs from the
    // roots, which can be several storeys below the struck branch.
    int contacts=0;
    for (auto it=embers_.rbegin();it!=embers_.rend() && contacts<3;++it)
        if (it->jetSource(now_,focus,out)) ++contacts;
    const auto count=embers_.size();
    for (std::size_t i=0;i<embers_.size();++i) {
        const auto e=embers_[i];
        const auto age=now_-e.start;
        auto advanced=e;
        burnTree(advanced,now_,summer,[&](Transfer pass) { spread(e,pass,ground); },[&] {
            auto& cell=edit(e.tree.cell);
            if (e.tree.trunk.shrub()) cell.uprooted.push_back(e.tree.trunk.base);
            else cell.charTree(e.tree.trunk,e.start+kSnagAge);
            ++revision_;
        });
        embers_[i].next=advanced.next;
        auto at=e.tree.at();
        if (glm::distance(at,focus)>420.) continue;
        if (e.tree.trunk.shrub()) {
            const auto power=float(1.-glm::smoothstep(8.,kBushBurn,age));
            if (power>0.f) out.push_back({at+glm::dvec3(0.,.32*e.tree.trunk.tip(),0.),{},.31f*power,.73f*power});
        } else if (age<kSnagAge) {
            const double climb=std::clamp(age*.09,0.,1.);
            const double h=e.tree.trunk.tip()*.68*climb;
            out.push_back({at+glm::dvec3(0.,.26,0.),{},.46f,.95f});
            out.push_back({at+glm::dvec3(0.,h,0.),{},.83f,1.f,0.,true});
            if (h>3.) {
                const double a=e.tree.trunk.base.x+age*.7,r=.65*e.tree.trunk.crown;
                out.push_back({at+glm::dvec3(r*std::sin(a),h*.82,r*std::cos(a)),{},.68f,.96f});
            }
        } else if (age<e.lifetime()) {
            const float heat=float(1.-glm::smoothstep(e.lifetime()-40.,e.lifetime(),age));
            out.push_back({at+glm::dvec3(0.,.26,0.),{},.4f*heat,.82f*heat});
            if (!summer || age>195.) continue;
            const double d=std::min(3.,(age-kSnagAge)/35.);
            if (count>128 && glm::distance(at,focus)>40.) continue;
            for (int j=0;j<3;++j) {
                const double angle=.49*at.x+2.0944*j+.09*std::sin(age*.36+j);
                auto patch=at+glm::dvec3(d*std::sin(angle),.05,d*std::cos(angle));
                if (ground) {
                    const glm::dvec2 xz(patch.x,patch.z);
                    patch.y=ground->ground(xz)+.05;
                    if (patch.y<=.05 || std::abs(patch.y-at.y)>d+.5 ||
                        ground->inlandWaterLevel(xz).value_or(0.)>patch.y) continue;
                }
                out.push_back({patch,{},.18f,.34f});
            }
        }
    }
    std::erase_if(embers_,[&](auto& e){ return now_-e.start>=e.lifetime(); });
    if (count && embers_.empty()) std::erase_if(groves_,[](auto& g){ return !g.second.loaded; });
}
}
