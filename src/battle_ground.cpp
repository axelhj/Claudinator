#include "battlefield.hpp"
#include "play.hpp"

#include <algorithm>
#include <cmath>

namespace battle {
namespace {
Point right(Point p) { return {p.y,-p.x}; }
}

void Field::refreshGround(Play& play,Point here) {
    // The opening town comes from the worker. Include any other streamed
    // streets the force reaches, even when the player arrives much later.
    if (districts_.size()>40) {
        const auto town=grid::cellAt(site_->centre.x,site_->centre.y);
        std::erase_if(walls_,[&](const Wall& b) {
            return std::abs(town.x-b.cell.x)>1 || std::abs(town.z-b.cell.z)>1;
        });
        districts_.clear();
    }
    if (districts_.empty())
        for (auto& b:walls_) districts_.insert(grid::key(b.cell));
    for (auto& [id,c]:play.cells_) {
        if (!c.loaded || districts_.contains(id)) continue;
        const auto origin=grid::cellOrigin(c.cell);
        if (glm::distance(origin+grid::kCellSize*.5,here)>600.) continue;
        districts_.insert(id);
        revision_=0;
        for (auto& b:c.buildings) {
            const Point f(b.forward),centre(b.footprint.centre());
            walls_.push_back({origin+Point(b.centre)+right(f)*centre.x+f*centre.y,f,
                              Point(b.footprint.size())*.5,c.cell,b.seed});
        }
    }
    if (revision_!=play.fires().revision()) {
        revision_=play.fires().revision();
        for (auto& b:walls_) {
            const auto* damage=play.fires().state(b.cell,b.seed);
            b.ruined=damage && damage->stage==fire::Stage::Rubble;
        }
    }
    std::erase_if(paths_,[&](auto& it){return clock_-it.second.last>2.;});
}

double Field::radius(Kind kind) {
    if (kind==Kind::Tank) return 4.05;
    if (kind==Kind::Truck) return 4.55;
    return 2.45;
}

glm::vec3 Field::normal(Point p,double span) const {
    const auto& land=plan_.island();
    const auto slope=[&](Point off){return (land.ground(p-off)-land.ground(p+off))/(2.*span);};
    return glm::normalize(glm::vec3(slope({span,0}),1,slope({0,span})));
}

double Field::floor(Play& play,Point p) const {
    const double h=plan_.island().ground(p);
    if (!play.loaded(p)) return h;
    const double ground=play.world().groundBelow(p.x,p.y,h+1.25,h-1.25);
    return ground>h-1.249 ? ground : h;
}

Point Field::clear(Point p,double r) const {
    // Multiple houses can meet at a corner. Resolve both sides and leave
    // a small margin so a path along the wall is still walkable.
    for (int pass=0;pass<4;++pass) {
        bool moved=false;
        for (auto& b:walls_) {
            if (b.ruined) continue;
            const auto d=p-b.centre;
            const auto extent=b.size+r;
            const double x=glm::dot(d,right(b.front)),z=glm::dot(d,b.front);
            const double dx=extent.x-std::abs(x),dz=extent.y-std::abs(z);
            if (dx<=0 || dz<=0) continue;
            p+=dx<dz ? right(b.front)*std::copysign(dx+.05,x) : b.front*std::copysign(dz+.05,z);
            moved=true;
        }
        if (!moved) break;
    }
    return p;
}

// Test the entire path against expanded, oriented footprints. Checking just
// the two ends lets a moving tank pop from one wall to its opposite wall.
bool Field::blocked(Point a,Point b,double r,const Wall** obstacle) const {
    double first=2.;
    for (auto& w:walls_) {
        if (w.ruined) continue;
        const auto x=right(w.front),z=w.front;
        const Point start(glm::dot(a-w.centre,x),glm::dot(a-w.centre,z));
        const Point v(glm::dot(b-a,x),glm::dot(b-a,z));
        double near=0.,far=1.;
        for (int i=0;i<2;++i) {
            double e=w.size[i]+r;
            if (std::abs(v[i])<1e-8) {
                if (std::abs(start[i])>=e) far=-1.;
            } else {
                const double t0=(-e-start[i])/v[i],t1=(e-start[i])/v[i];
                near=std::max(near,std::min(t0,t1));
                far=std::min(far,std::max(t0,t1));
            }
        }
        if (near<=far && near<first) {
            if (!obstacle) return true;
            first=near;
            *obstacle=&w;
        }
    }
    return first<=1.;
}

Point Field::tracked(Key k,Point fallback) const {
    const auto i=paths_.find(k);
    return i==paths_.end() ? fallback : i->second.at;
}

Point Field::route(Key k,Point destination,double r) {
    const auto& land=plan_.island();
    auto [it,first]=paths_.try_emplace(k,Path{destination,clock_});
    auto& path=it->second;
    const double dt=std::min(.12,clock_-path.last);
    path.last=clock_;
    if (first || blocked(path.at,path.at,r) || land.reservesWater(path.at,.4)) {
        // Find space in a tight block instead of pushing out through a
        // neighbouring house. Also handles newly streamed colliders.
        for (int i=0;i<64;++i) {
            const auto p=destination+Point(std::cos(i*2.4),std::sin(i*2.4))*std::sqrt(double(i))*(r+1.);
            if (!blocked(p,p,r) && !land.reservesWater(p,r) && normal(p,1.).y>.74f)
                return path.at=p;
        }
        return path.at;
    }
    if (dt<=0 || glm::distance(path.at,destination)<.001) return path.at;
    const Wall* w=nullptr;
    auto goal=destination;
    if (blocked(path.at,goal,r,&w)) {
        double shortest=1e30;
        goal=path.at;
        for (double i:{-1.,1.}) for (double j:{-1.,1.}) {
            const auto q=w->centre+right(w->front)*(i*(w->size.x+r+.25))+w->front*(j*(w->size.y+r+.25));
            const double d=glm::distance(path.at,q);
            if (d<.08 || blocked(path.at,q,r)) continue;
            const auto cost=d+glm::distance(q,destination)+(blocked(q,destination,r) ? 5. : 0.);
            if (cost<shortest) shortest=cost,goal=q;
        }
    }
    const auto limit=(personOf(k) ? 4.8 : 13.)*dt;
    const auto p=glm::mix(path.at,goal,std::min(1.,limit/std::max(.001,glm::distance(goal,path.at))));
    const auto slope=std::abs(land.ground(p)-land.ground(path.at));
    if (slope<.09+glm::distance(path.at,p)*.8 && !land.reservesWater(p,r) && normal(p,1.).y>.74f)
        path.at=p;
    return path.at;
}

}
