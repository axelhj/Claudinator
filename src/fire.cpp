#include "fire.hpp"
#include "gen/colliders.hpp"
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

// Take the actual facade openings, including annexes and irregular bays.
// Sample only once on ignition, never while drawing or advancing the clock.
void windows(Building& b,const gen::Placement& p) {
    std::vector<Vertex> mesh;
    MeshBuilder m(mesh);
    if (p.fuel) gen::drawForecourt(m,p,0);
    else gen::generateBuilding(m,p.model(),0);
    std::vector<Pane> panes;
    for (std::size_t i=0;i+2<mesh.size();i+=3) {
        const auto& v=mesh[i];
        if (v.material!=std::uint32_t(Material::Glass) || std::abs(v.normal.y)>.2f) continue;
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
    // A neighbouring cell may own a street tree outside its nominal bounds.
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
    auto& s=b.view;
    s.seed=p.seed;
    s.hit=rotate({-b.front.x,b.front.y},glm::vec3(at-b.origin));
    s.house=p.type==gen::BuildingType::Victorian || p.type==gen::BuildingType::Villa ||
            p.type==gen::BuildingType::Barn || p.type==gen::BuildingType::Shed;
    s.bottom=std::max(0.f,std::floor(s.hit.y/3.5f)*3.5f);
    b.nextFloor=s.top=s.bottom+3.5f;
    if (const auto plan=gen::interiorPlan(p,grid::cellOrigin(cell)); plan && !plan->floors.empty()) {
        s.house=s.house || plan->use==gen::InteriorUse::House;
        s.floors=int(plan->floors.size());
        const auto level=std::size_t(plan->floorAt(s.hit.y));
        s.bottom=plan->floors[level].base;
        s.top=plan->floors[level].top;
        const bool climbs=rng::hash(p.seed,0x511)%2 && level+1<plan->floors.size();
        b.nextFloor=climbs ? plan->floors[level+1].top : s.top;
    }
    if (p.type==gen::BuildingType::Shed && !p.model().shed.garage && rng::hash(p.seed,0x6A50)%2) {
        b.bottleDelay=40.+rng::hash(p.seed,0x6A51)%51;
        const auto c=p.footprint.centre();
        b.bottle={c.x,.53f,c.y};
    }
    b.catches=s.house && rng::hash(p.seed,0xF1AE)%10<7;
    b.falls=b.catches && rng::hash(p.seed,0xB34A)%3!=0;
    if (s.house) { s.bottom=-20; b.nextFloor=s.top=200; }
    b.extent=s.house ? 200.f : 11.f;
    s.radius=2.8f;
    if (findWindows) windows(b,p);
    return b;
}

bool Building::advance(double now) {
    const auto age=now-start;
    const auto previous=view.stage;
    if (bottleDelay && age>=bottleDelay) view.stage=Stage::Rubble;
    else if (age>=7200.) view.stage=falls ? Stage::Collapsed : Stage::Scorched;
    else if (!catches && age>=180.) view.stage=Stage::Scorched;
    else if (age>=60.) view.stage=Stage::Vented;
    else if (age>=35.) view.stage=Stage::Spread;
    else if (age>=15.) view.stage=Stage::Room;
    if (age>=35.) { view.top=nextFloor; view.radius=extent; }
    else if (age>=15.) view.radius=6.5f;
    return previous!=view.stage;
}
void Building::sources(std::vector<fx::Source>& out,double now) const {
    if (!view.burning()) return;
    const bool open=view.stage==Stage::Vented;
    if (view.house && out.size()<26) out.push_back({world(view.hit),{},.64f,.95f});
    unsigned n=0;
    for (const auto& pane:vents) {
        if (n>=6 || out.size()>=26) break;
        if (!view.affected(pane.centre)) continue;
        const auto dir=rotate(front,pane.normal);
        const float intensity=.9f+.1f*std::sin(float(now)*3.f+pane.distance);
        out.push_back({world(pane.centre+pane.normal*(open ? .32f : -.58f)),
                       dir*(open ? 2.8f : 0.f),open ? 1.f : 0.f,open ? intensity : .29f});
        ++n;
    }
    if (!n && !view.house && open && out.size()<26) out.push_back({world(view.hit),{},.85f,.9f});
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
    const auto id=grid::key(c);
    if (std::find(dirty_.begin(),dirty_.end(),id)==dirty_.end()) dirty_.push_back(id);
    Cell& cell=changes_[id];
    cell.coord=c;
    return cell;
}

std::vector<Snapshot> Scene::takeUpdates() {
    std::vector<Snapshot> out;
    for (auto id:dirty_) out.push_back(std::make_shared<const Cell>(changes_.at(id)));
    dirty_.clear();
    return out;
}

void Scene::publish(const Building& b) {
    ++revision_;
    auto& cell=edit(b.cell);
    auto view=b.view;
    if (view.stage>=Stage::Vented && !view.ruined())
        for (auto& pane:b.vents) if (view.affected(pane.centre))
            view.broken.push_back(pane.centre-pane.normal*.03f);
    for (auto& s:cell.buildings)
        if (s.seed==view.seed) { s=std::move(view); return; }
    cell.buildings.push_back(std::move(view));
}

void Scene::light(const gen::Placement& p,grid::CellCoord c,glm::dvec3 hit,bool explosive) {
    if (p.fuel) return;
    const auto* s=state(c,p.seed);
    if (s && (!explosive || !s->house || s->ruined())) return;
    auto b=ignite(p,c,hit,now_);
    if (explosive && b.view.house) {
        b.view.stage=Stage::Rubble;
        std::erase_if(buildings_,[&](const auto& a){ return a.cell==c && a.view.seed==p.seed; });
    }
    publish(b);
    if (b.view.burning()) buildings_.push_back(std::move(b));
}

bool Scene::shatter(gen::InteriorPlan& plan,grid::CellCoord c) const {
    const auto* s=state(c,plan.seed);
    if (!s || s->stage<Stage::Vented || s->ruined()) return false;
    const auto count=plan.broken.size();
    for (auto opening:s->broken) plan.breakWindow(plan.world(opening));
    return plan.broken.size()!=count;
}

void Scene::load(grid::CellCoord c,std::vector<Trunk> trees) {
    groves_[grid::key(c)]={std::move(trees),true};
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
            return glm::distance(q,glm::clamp(q,glm::dvec2(0.),glm::dvec2(grid::kCellSize)))<12.;
        });
        if (nearFire) it->second.loaded=false;
        else groves_.erase(it);
    }
}

void Scene::light(const Tree& t) {
    if (const auto* cell=changes(t.cell)) {
        if (cell->missing(t.trunk.base)) return;
        for (const auto& other:cell->trees) if (t.trunk.base==other.base) return;
    }
    for (const auto& e:embers_) if (e.tree.cell==t.cell && e.tree.trunk.base==t.trunk.base) return;
    embers_.push_back({t,now_});
}

// Battle reports a strike against a group. A reported hit only demolishes
// a structure if its real projected collision shape also contains the strike.
void Scene::impact(const gen::Placement& p,grid::CellCoord cell,glm::dvec2 at,float radius,bool destructive) {
    const auto* old=state(cell,p.seed);
    if (old && (!destructive || old->ruined())) return;
    const auto origin=grid::cellOrigin(cell);
    const auto local=glm::vec2(at-origin);
    const auto d=local-p.centre;
    const glm::vec2 q(glm::dot(d,glm::vec2(p.forward.y,-p.forward.x)),glm::dot(d,p.forward));
    if (glm::distance(q,glm::clamp(q,p.footprint.min,p.footprint.max))>radius+1.f) return;
    float best=radius;
    glm::vec2 contact{};
    bool touched=false,inside=false;
    for (const auto& box:gen::buildingBoxes(p)) {
        const auto centre=glm::vec2(box.centre.x,box.centre.z);
        const auto half=glm::vec2(box.half.x,box.half.z);
        const glm::vec2 right(box.forward.y,-box.forward.x);
        const glm::vec2 uv(glm::dot(local-centre,right),glm::dot(local-centre,box.forward));
        auto edge=glm::clamp(uv,-half,half);
        const auto dist=glm::distance(uv,edge);
        if (dist>best) continue;
        touched=true;
        inside=dist==0.f;
        if (inside) {
            // For a small round on a broad roof, light the nearest wall.
            const auto inset=half-glm::abs(uv);
            const int axis=inset.x<inset.y ? 0 : 1;
            edge[axis]=std::copysign(half[axis],uv[axis]);
        }
        best=dist;
        contact=centre+right*edge.x+box.forward*edge.y;
        if (inside) break;
    }
    const bool ruin=inside && destructive;
    if (!touched || (!ruin && old)) return;
    auto b=ignite(p,cell,{origin.x+contact.x,p.base+1.5,origin.y+contact.y},now_,!ruin);
    if (ruin) {
        b.view.stage=Stage::Rubble;
        std::erase_if(buildings_,[&](const auto& a){return a.cell==cell && a.view.seed==p.seed;});
    }
    publish(b);
    if (!ruin) buildings_.push_back(std::move(b));
}

void Scene::scorch(grid::CellCoord cell,const Scorch& mark,bool destructive) {
    const auto centre=glm::vec2(mark.centre.x,mark.centre.z);
    const auto toCell=glm::distance(centre,glm::clamp(centre,glm::vec2(0),glm::vec2(grid::kCellSize)));
    if (toCell<=mark.radius) {
        const auto* old=changes(cell);
        const bool covered=old && std::any_of(old->marks.begin(),old->marks.end(),[&](const auto& m) {
            return m.ownsDecal==mark.ownsDecal && m.radius>=mark.radius &&
                glm::distance(m.centre,mark.centre)<.18f*m.radius;
        });
        if (!covered) { edit(cell).marks.push_back(mark); ++revision_; }
    }
    const auto grove=groves_.find(grid::key(cell));
    if (grove==groves_.end()) return;
    for (const auto& t:grove->second.roots) {
        const auto delta=t.base-mark.centre;
        const glm::vec2 xz(delta.x,delta.z);
        const float h=delta.y-glm::dot(mark.slope,xz);
        const float dist=std::sqrt(glm::dot(xz,xz)+h*h);
        if (dist>mark.radius+t.crown*.5f) continue;
        if (!destructive || dist>mark.radius*.47f+t.radius) { light({cell,t}); continue; }
        if (const auto* prior=changes(cell); prior && prior->missing(t.base)) continue;
        auto& damage=edit(cell);
        damage.uprooted.push_back(t.base);
        std::erase_if(damage.trees,[&](auto& snag){return snag.base==t.base;});
        std::erase_if(embers_,[&](auto& e){return e.tree.cell==cell && e.tree.trunk.base==t.base;});
        ++revision_;
    }
}

void Scene::heat(glm::dvec3 at,double r) { flame(at,at,r); }

void Scene::flame(glm::dvec3 start,glm::dvec3 end,double reach) {
    const auto ray=end-start;
    const auto flat=glm::dvec2(ray.x,ray.z);
    const double len=std::max(1e-10,glm::dot(flat,flat));
    nearby((start+end)*.5,glm::length(ray)*.5+reach,[&](auto c){
        const auto it=groves_.find(grid::key(c));
        if (it==groves_.end()) return;
        for (auto& trunk:it->second.roots) {
            Tree t{c,trunk};
            const auto base=t.at();
            const auto delta=base-start;
            const double closest=glm::dot(glm::dvec2(delta.x,delta.z),flat)/len;
            const auto touches=[&](double low,double high,double radius) {
                double from=0.,to=1.;
                if (std::abs(ray.y)<1e-9) {
                    if (-delta.y<low-reach || -delta.y>high+reach) return false;
                } else {
                    const double a=(delta.y+low-reach)/ray.y,b=(delta.y+high+reach)/ray.y;
                    from=std::max(0.,std::min(a,b));
                    to=std::min(1.,std::max(a,b));
                    if (from>to) return false;
                }
                const auto d=delta-ray*std::clamp(closest,from,to);
                return d.x*d.x+d.z*d.z<=(reach+radius)*(reach+radius);
            };
            if (touches(0.,trunk.height,trunk.radius) ||
                touches(.84*trunk.height,trunk.tip(),trunk.crown>0.f ? trunk.crown : 4.*trunk.radius)) light(t);
        }
    });
}

void Scene::spread(const Ember& e,double radius,bool creep) {
    const auto root=e.tree.at();
    nearby(root,radius,[&](auto c){
        const auto it=groves_.find(grid::key(c));
        if (it==groves_.end()) return;
        for (auto& trunk:it->second.roots) {
            Tree target{c,trunk};
            const auto p=target.at();
            const auto d=glm::distance(root,p);
            if (d<.01 || (creep && (d>radius || d<=2.))) continue;
            if (!creep && d>radius) {
                // A typical patch has trunks eight metres apart. Compare the
                // dense crowns too, including vertical separation on a slope.
                const auto& a=e.tree.trunk;
                const double horizontal=std::max(0.,std::hypot(p.x-root.x,p.z-root.z)-a.crown-trunk.crown);
                const double vertical=std::max({0.,root.y+.48*a.tip()-p.y-trunk.tip(),
                                                p.y+.48*trunk.tip()-root.y-a.tip()});
                if (a.crown<=0 || trunk.crown<=0 || std::hypot(horizontal,vertical)>radius) continue;
            }
            const auto chance=rng::hash(grid::key(c),std::llround(p.x*100),std::llround(p.z*100),
                                        std::llround(root.x*100),std::llround(root.z*100));
            if (chance%100<(creep ? 73u : 91u)) {
                const auto before=embers_.size();
                light(target);
                if (embers_.size()>before) embers_.back().start=e.start+(creep ? 180. : 7.);
            }
        }
    });
}

void Scene::update(double dt,glm::dvec3 focus,fx::Particles& particles,std::vector<fx::Source>& out,
                   const terrain::Island* ground) {
    now_+=dt;
    for (auto& b:buildings_) {
        const bool visible=glm::distance(focus,b.world(b.view.hit))<420.;
        if (b.advance(now_)) {
            if (b.view.stage==Stage::Rubble) bottleBlasts_.push_back(b.world(b.bottle));
            publish(b);
            if (visible && b.view.stage==Stage::Vented)
                for (auto& pane:b.vents) if (b.view.affected(pane.centre))
                    particles.shatter(b.world(pane.centre),rotate(b.front,pane.normal));
        }
        if (visible) b.sources(out,now_);
    }
    std::erase_if(buildings_,[](auto& b){ return !b.view.burning(); });
    const auto count=embers_.size();
    for (std::size_t i=0;i<embers_.size();++i) {
        const auto e=embers_[i]; // Spread may grow the vector.
        const auto age=now_-e.start;
        if (age>=7. && e.next<1) { embers_[i].next=1; spread(e,2.,false); }
        if (age>=kSnagAge && e.next<2) {
            embers_[i].next=2;
            edit(e.tree.cell).trees.push_back(e.tree.trunk);
        }
        if (age>=180. && e.next<3) {
            embers_[i].next=3;
            if (summer) spread(e,3.,true);
        }
        auto at=e.tree.at();
        if (out.size()>=26 || glm::distance(at,focus)>320.) continue;
        if (age<kSnagAge) {
            const double climb=std::clamp(age*.09,0.,1.);
            const double h=e.tree.trunk.tip()*.68*climb;
            out.push_back({at+glm::dvec3(0.,.26,0.),{},.46f,.95f});
            out.push_back({at+glm::dvec3(0.,h,0.),{},.83f,1.f});
            if (h>3.) {
                const double a=e.tree.trunk.base.x+age*.7,r=.65*e.tree.trunk.crown;
                out.push_back({at+glm::dvec3(r*std::sin(a),h*.82,r*std::cos(a)),{},.68f,.96f});
            }
        } else if (summer && age<kEmberLife) {
            const double d=std::min(3.,(age-kSnagAge)/35.);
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
    std::erase_if(embers_,[&](auto& e){ return now_-e.start>=kEmberLife; });
    if (count && embers_.empty()) std::erase_if(groves_,[](auto& g){ return !g.second.loaded; });
}
}
