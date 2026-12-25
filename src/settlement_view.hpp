#pragma once
#include "views.hpp"

namespace views {
inline View settlementView(View v, const town::Plan& plan) {
    const std::string_view name=v.name;
    const auto& land=plan.island();
    const auto frame=[&](glm::dvec2 p,glm::dvec2 target,float h,float y) {
        v.pos={float(p.x),h,float(p.y)};
        v.target={float(target.x),y,float(target.y)};
        return v;
    };
    if (name=="parcels") {
        // Find a group of real crop meshes, including patches cut by roads or water.
        const auto start=grid::cellAt(v.pos.x,v.pos.z);
        double best=0;
        for (int z=-8;z<=8;z+=2) for (int x=-8;x<=8;x+=2) {
            const grid::CellCoord cell{start.x+x,start.z+z};
            const auto at=grid::cellOrigin(cell)+grid::kCellSize*.5;
            if (!plan.farmland(at)) continue;
            double score=0;
            gen::forEachField(plan,cell,[&](const gen::CropField& f) {
                double area=0;
                for (std::size_t k=0;k<f.poly.size();++k) {
                    const auto a=f.poly[k]-at,b=f.poly[(k+1)%f.poly.size()]-at;
                    area+=a.x*b.y-b.x*a.y;
                }
                score+=std::sqrt(std::abs(area));
            });
            if (score>best) {
                best=score;
                v=frame(at+glm::dvec2(65.,280.),at,495.f,0.f);
            }
        }
        return v;
    }
    if (name=="loading-yard" || name=="front-walk") {
        const bool loading=name=="loading-yard";
        for (const auto& plot : plan.plots()) {
            if (plot.zone!=(loading ? grid::Zone::Industrial : grid::Zone::Residential)) continue;
            const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
            for (const auto& p : gen::planCell(plan,cell)) {
                if (p.fuel || p.walk.truck!=loading || p.walk.width<=0 || p.walk.gate.y-p.walk.start.y<3) continue;
                const auto c=grid::cellOrigin(cell)+glm::dvec2(p.centre);
                const auto eye=c+glm::dvec2(p.walk.at(1)+p.walk.front*(loading ? 12.f : 7.f)+p.walk.right()*5.f);
                return frame(eye,c,loading ? 6.f : 3.2f,loading ? 2.8f : 2.f);
            }
        }
        return v;
    }
    if (name=="fuel") {
        for (const auto& plot : plan.plots()) {
            if (plot.zone!=grid::Zone::Industrial && plot.zone!=grid::Zone::Office) continue;
            const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
            for (const auto& p : gen::planCell(plan,cell)) if (p.fuel) {
                const auto f=glm::dvec2(p.forward), s=glm::dvec2(f.y,-f.x);
                const auto at=grid::cellOrigin(cell)+glm::dvec2(p.centre)+f*double(p.footprint.max.y-7);
                return frame(at+f*22.+s*11.,at,4.f,2.4f);
            }
        }
    }
    if (name=="outer-suburb" && !plan.metro().metros().empty()) {
        const auto centre=plan.metro().metros().front().centre;
        for (const auto& [key,tile] : plan.metro().districts()) {
            const auto p=town::layoutCentre(tile.cell);
            if (tile.metro || tile.use!=town::District::Suburb || glm::distance(centre,p)<10000.) continue;
            const auto layout = plan.layout(tile.cell);
            if (!layout || layout->plots.size() < 80) continue;
            const auto home = layout->plots[layout->plots.size()/2].centre;
            if (gen::planCell(plan,grid::cellAt(home.x,home.y)).empty()) continue;
            return frame(home+glm::normalize(home-centre)*255.,home,147.f,8.f);
        }
        return v;
    }
    double best=-1e9;
    glm::dvec2 target{}, eye{};
    for (const auto& village : plan.towns()) {
        if (!village.village) continue;
        const auto centre=village.centre;
        const auto delta=[&](glm::dvec2 d){return land.ground(centre+d)-land.ground(centre-d);};
        const auto slope=glm::dvec2(delta({135,0}),delta({0,135}));
        if (glm::length(slope)<1.) continue;
        const auto toward=glm::normalize(slope);
        double score=glm::length(slope);
        const glm::dvec2 side(-toward.y,toward.x);
        auto at=centre+(.76*side-.65*toward)*(name=="hillside-far" ? 650. : 189.);
        if (name=="waterfront") {
            if (village.continental) continue;
            double near=1e9;
            for (const auto& r : land.watershed().reaches()) {
                const double distance=glm::distance(centre,r.from.position)-r.from.halfWidth;
                const double cost=distance-std::min(180.,2.8*r.from.halfWidth);
                if (cost<near) near=cost,at=r.from.position;
            }
            score-=near*.65;
            const auto bank=glm::normalize(centre-at);
            at += glm::dvec2(-bank.y,bank.x)*120. - bank*82.;
        }
        if (score+55.<best) continue;
        const auto home=grid::cellAt(centre.x,centre.y);
        score+=std::min(55.,double(gen::planCell(plan,home).size())*2.);
        if (score>best) best=score,target=centre,eye=at;
    }
    if (name=="hillside-road") return frame(target,target+glm::normalize(target-eye)*50.,2.3f,1.9f);
    return frame(eye,target,name=="hillside-far" ? 125.f : name=="waterfront" ? 52.f : 32.f,6.f);
}
} // namespace views
