#include "gen/esplanade.hpp"
#include "gen/hedge.hpp"
#include "gen/parking.hpp"
#include "gen/parking_pose.hpp"
#include "gen/plant_site.hpp"
#include "gen/road_parts.hpp"
#include "gen/street_trees.hpp"
#include "gen/esplanade_paving.hpp"

namespace gen::avenue {
namespace {
using namespace town::esplanade;

template<class Visit>
void blocks(const town::Road& road,Point origin,Visit visit) {
    for (std::size_t i=1;i<road.pts.size();++i) {
        const auto a=road.pts[i-1],b=road.pts[i];
        const double margin=curbside(road) ? width*.5+1. : 10.;
        if (glm::any(glm::greaterThan(glm::min(a,b),origin+grid::kCellSize+margin)) ||
            glm::any(glm::lessThan(glm::max(a,b),origin-margin))) continue;
        const Block block(a,b,curbside(road));
        if (block.active()) visit(block);
    }
}

struct Street {
    const town::Plan& plan;
    Point origin;
    const roadparts::StreetSurface& surface;
    double lift;
    Street(const town::Plan& p,Point o,const roadparts::StreetSurface& s,const town::Road& r)
        :plan(p),origin(o),surface(s),lift(roadparts::liftOf(r.kind)+town::kLayerLift*r.layer) {}
    double height(Point p) const {
        return surface.height(p,gen::roadHeight(plan.island(),p),lift,0.);
    }
};

template<class Visit>
void gardens(const town::Plan& plan,const town::RoadView& view,Point origin,Visit visit) {
    std::optional<roadparts::StreetSurface> surface;
    for (const auto& ref:view.roads) {
        const auto& road=*ref.road;
        if (!divided(road)) continue;
        blocks(road,origin,[&](const Block& b) {
            if (!surface) {
                surface.emplace(plan.roads(),origin);
                for (const auto& neighbour:view.roads) surface->add(*neighbour.road);
            }
            const Street street(plan,origin,*surface,road);
            for (const int side:{1,-1}) visit(street,b,side,b.row(side));
        });
    }
}
}

void park(std::vector<Plant>& cars,const town::Plan& plan,grid::CellCoord cell,
          const town::Road& road,const roadparts::StreetSurface& surface) {
    const auto origin=grid::cellOrigin(cell);
    const Street street(plan,origin,surface,road);
    blocks(road,origin,[&](const Block& b) {
        for (const int side:{1,-1}) {
            const auto row=b.row(side);
            if (!row.parking()) continue;
            const double turn=row.curb ? 1. : -1.;
            const auto into=double(side)*(b.forward*std::cos(row.angle())+turn*b.right*std::sin(row.angle()));
            for (int group=0;group<row.groups();++group) {
                const auto bays=row.stalls(group);
                for (int slot=0;slot<bays.count;++slot) {
                    const auto site=b.at(bays.at(slot),side*bays.depth);
                    if (grid::cellAt(site.x,site.y)!=cell) continue;
                    Rng r(rng::hash(plan.seed(),b.seed,side,group,slot));
                    if (!r.chance(.71f)) continue;
                    auto model=pickModel(r,false);
                    const auto bounds=carHalfExtents(model);
                    if (bounds.x>1.08f || bounds.z>2.7f) model=Model::Hatchback;
                    const auto dir=row.style==Style::Perpendicular && r.chance(.22f) ? -into : into;
                    const auto d=site-origin;
                    Plant item{model,{float(d.x),0.f,float(d.y)},float(std::atan2(dir.x,dir.y)),
                               1.f,pickPaint(r,model)};
                    seatParkedCar(item,[&](double x,double z) {
                        return street.height(site+dir*z+Point(dir.y,-dir.x)*x);
                    });
                    cars.push_back(item);
                }
            }
        }
    });
}

void plant(PlantSite& c,const town::RoadView& view) {
    gardens(c.plan,view,c.origin,[&](const Street& street,const Block& b,int side,Row row) {
        Rng type(rng::hash(c.plan.seed(),b.seed,0xF9A));
        const auto species=townTree(type,c.plan,b.from);
        // Stagger the lights between the two verges. Each pole stands
        // just outside a hedge opening, with its arm over the promenade.
        const auto lit=[&](int i){return side==(((b.seed>>10)+i)&1 ? 1 : -1);};
        const auto lamp=[&](int i){return row.tree(i)+(i==row.groups() ? -1. : 1.)*(row.curb ? .48 : .94);};
        if (c.bushes) for (int i=0;i<=row.groups();++i) if (lit(i)) {
            const auto root=b.at(lamp(i),side*row.lamp());
            if (!c.owns(root)) continue;
            const auto d=root-c.origin,face=b.right*double(-side);
            const auto y=street.height(root)+kKerbHeight;
            c.out.push_back({Model::Lantern,{float(d.x),float(y),float(d.y)},
                             float(std::atan2(face.x,face.y)),.91f,{1.f,1.f,1.f}});
        }
        // With the full bay on the sidewalk side, stagger a smaller
        // tree opposite each lantern in the breaks between hedges.
        if (row.curb) for (int i=0;i<=row.groups();++i) if (!lit(i)) {
            const auto root=b.at(row.tree(i),side*row.lamp());
            if (!c.owns(root)) continue;
            Rng r(rng::hash(b.seed,0xA72,side,i));
            c.put(streetTree(c.plan,root,species,b.seed),root,r,.81f);
            c.out.back().pos.y=float(street.height(root)+kKerbHeight);
        }
        const int n=row.groups()*(row.parking() ? 1 : 2);
        for (int i=0;i<=n;++i) {
            Rng r(rng::hash(b.seed,0xD17,side,i));
            const double t=2.+(b.length-4.)*i/n;
            const auto point=b.at(t,side*(row.parking() ? row.treeLine() : r.uniform(4.7f,6.f)));
            if (c.owns(point)) {
                c.put(streetTree(c.plan,point,species,b.seed),point,r,.89f);
                c.out.back().pos.y=float(street.height(point)+kKerbHeight);
            }
        }
        if (row.parking() || !c.bushes) return;
        for (int group=0;group<row.groups();++group) {
            const auto seat=b.at(row.seat(group,side),side*3.48);
            if (c.owns(seat)) c.bench(seat,b.right*double(-side),street.height(seat)+kKerbHeight);
        }
    });
}

void hedges(MeshBuilder& m,const town::Plan& plan,const town::RoadView& view,
            grid::CellCoord cell,int lod,std::vector<FencePanel>* panels,const fire::Cell* damage) {
    if (lod>=2) return;
    const auto origin=grid::cellOrigin(cell);
    gardens(plan,view,origin,[&](const Street& street,const Block& b,int side,Row row) {
        FenceSpec spec;
        spec.style=FenceStyle::Hedge;
        spec.seed=rng::hash(plan.seed(),b.seed,0xFE4);
        for (int i=0;i<12 && gen::hedges::form(spec.seed).width>.91f;++i)
            spec.seed=rng::hash(spec.seed,i);
        spec.height=std::clamp(gen::hedges::form(spec.seed).front,.64f,.96f);
        spec.color={.89f,1.04f,.83f};
        const auto ground=[&](glm::vec2 p){return float(street.height(origin+Point(p))+kKerbHeight);};
        const double offset=side*(walk+hedge)*.5;
        const auto run=[&](double a,double z) {
            const auto middle=b.at((a+z)*.5,offset);
            if (grid::cellAt(middle.x,middle.y)!=cell) return;
            fenceRun(m,{glm::vec2(b.at(a,offset)-origin),glm::vec2(b.at(z,offset)-origin)},
                     spec,ground,lod,panels,damage);
        };
        for (int i=0;i<row.groups();++i) {
            const double a=row.tree(i)+1.2,z=row.tree(i+1)-1.2;
            if (row.parking()) run(a,z);
            else {
                const double centre=row.seat(i,side);
                run(a,centre-benchHalf);
                run(centre+benchHalf,z);
            }
        }
    });
}
}
