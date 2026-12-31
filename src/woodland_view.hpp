#pragma once

#include "gen/forest.hpp"
#include "gen/yard.hpp"
#include "views.hpp"

#include <optional>

namespace views {

inline View gardenHedge(View v,const town::Plan& plan) {
    const auto centre=plan.startCentre();
    const auto base=grid::cellAt(centre.x,centre.y);
    const auto name=std::string_view(v.name);
    const bool trimmed=name=="hedge-low";
    const bool wide=name=="hedge-wide";
    double best=-1.e9;
    for (int step=0;step<5;++step) for (int i=-step;i<=step;++i) for (int j=-step;j<=step;++j) {
        if (std::max(std::abs(i),std::abs(j))!=step) continue;
        const grid::CellCoord cell{base.x+i,base.z+j};
        const auto origin=grid::cellOrigin(cell);
        const auto plots=plan.plotsAt(cell);
        if (plots.plots.empty()) continue;
        std::vector<gen::FencePanel> panels;
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        gen::addCellFences(m,plan,cell,1,&panels);
        for (const auto& panel:panels) {
            if (panel.style!=gen::FenceStyle::Hedge) continue;
            const auto p=origin+glm::dvec2(panel.midpoint());
            for (const auto& ref:plots.plots) {
                const auto& plot=*ref.plot;
                const auto along=plot.right(),out=plot.front;
                const auto local=p-plot.centre;
                if (std::abs(glm::dot(local,out)-plot.size.y*.5)>.65) continue;
                const auto end=glm::dot(local,along);
                if (std::abs(end)>plot.size.x*.5-.4 || std::abs(end)<1.9) continue;
                const double sign=end>0. ? 1. : -1.;
                const auto eye=p+3.1*out+sign*3.4*along,target=p-sign*1.1*along;
                const double h=plan.island().ground(p),floor=plan.island().ground(eye);
                if (std::abs(h-floor)>.8) continue;
                const double score=-(wide ? 2.*std::abs(panel.width-1.11)+.24*std::abs(panel.height-1.2) :
                    std::abs(panel.height-(trimmed ? .62 : 1.62))+.14*std::abs(h-floor));
                if (score<=best) continue;
                best=score;
                v={v.name,{float(eye.x),1.52f,float(eye.y)},
                   {float(target.x),float(h+.62*panel.height-plan.island().ground(target)),float(target.y)},65.f};
            }
        }
        if (best>-.12) return v;
    }
    return v;
}

inline View woodland(View v,const town::Plan& plan) {
    const auto& land=plan.island();
    const auto p=land.mainCentre()-land.beachDir()*215000.;
    const auto cell=grid::cellAt(p.x,p.y);
    std::vector<gen::Plant> plants;
    const auto name=std::string_view(v.name);
    double best=-1.e8;
    glm::dvec2 focus=p;
    for (int n=0;n<24 && best<18.;++n) {
        const grid::CellCoord c{cell.x+(n%5-2)*3,cell.z+(n/5-2)*3};
        const auto centre=grid::cellOrigin(c)+.5*grid::kCellSize;
        if (land.ground(centre)<4.) continue;
        plants.clear();
        gen::addForest(plants,plan,c,0);
        if (name=="wood-ficus") {
            for (const auto& tree:plants) {
                if (tree.model!=gen::Model::Ficus || tree.scale<.88f) continue;
                const auto root=grid::cellOrigin(c)+glm::dvec2(tree.pos.x,tree.pos.z);
                for (auto facing:{glm::dvec2(.8,.6),glm::dvec2(-.8,.6),glm::dvec2(.6,-.8)}) {
                    const auto eye=root+facing*9.;
                    if (land.ground(eye)<3. || std::abs(land.ground(eye)-tree.pos.y)>1.) continue;
                    if (std::any_of(plants.begin(),plants.end(),[&](const auto& p) {
                        if (&p==&tree || !gen::hasImpostor(p.model)) return false;
                        const auto at=grid::cellOrigin(c)+glm::dvec2(p.pos.x,p.pos.z);
                        return town::segmentDistance(at,eye,root)<2.7;
                    })) continue;
                    return {v.name,{eye.x,1.8,eye.y},{root.x,4.2,root.y},74.f};
                }
            }
        }
        for (int j=-2;j<=2;++j) for (int i=-2;i<=2;++i) {
            const glm::dvec2 eye=centre+glm::dvec2(i,j)*28.;
            const auto local=eye-grid::cellOrigin(c);
            const auto floor=land.ground(eye);
            if (floor<5. || plan.waterReserved(eye) || plan.onAirfield(eye,10.)) continue;
            double score=0.;
            for (const auto& plant:plants) {
                const glm::dvec2 d=glm::dvec2(plant.pos.x,plant.pos.z)-local;
                const auto r2=glm::dot(d,d);
                if (r2<5.) {score=-1000.; break;}
                if (!gen::hasImpostor(plant.model)) continue;
                if (r2<144.) score+=1.2;
                if (r2<900. && d.y<0.) score+=.31;
                if (d.y<0. && d.y>-6. && std::abs(d.x)<1.4) score-=7.;
            }
            score-=2.*std::abs(land.ground(eye-glm::dvec2(0.,8.))-floor);
            if (score>best) {focus=eye; best=score;}
        }
    }
    const double h=land.ground(focus);
    const auto at=[&](glm::dvec2 xz,double y) { return glm::vec3(xz.x,h+y-land.ground(xz),xz.y); };
    const double range=name=="wood-near" ? 205. : name=="wood-fade" ? 300. :
                       name=="wood-disc" ? 430. : name=="wood-outer" ? 590. : name=="wood-beyond" ? 790. : 0.;
    if (range>0.) {
        const auto eye=focus+glm::dvec2(.324,.432)*range;
        return {v.name,at(eye,.84167*range),at(focus,0.),float(glm::degrees(2.*std::atan(118./range)))};
    }
    // Look out across the same stand at the clouds above the distant canopy.
    if (name=="wood-north") return {v.name,at(focus,185.),at(focus+glm::dvec2(0.,-470.),95.),57.f};
    if (name=="wood-west") return {v.name,at(focus,138.),at(focus+glm::dvec2(-450.,0.),66.),48.f};
    if (name=="wood-east") return {v.name,at(focus,260.),at(focus+glm::dvec2(555.,0.),158.),54.f};
    if (name=="wood-south") return {v.name,at(focus,95.),at(focus+glm::dvec2(0.,410.),40.),47.f};
    if (name=="wood-detail") return {v.name,at(focus,plan.frame().jungle() ? 1.22 : .72),
                                     at(focus+glm::dvec2(.55,-3.),.34),61.f};
    if (name=="wood-crown") return {v.name,at(focus,1.64),at(focus+glm::dvec2(-7.,-4.),14.),79.f};
    if (name=="wood-flight") return {v.name,at(focus+glm::dvec2(52.,84.),96.),at(focus,4.),65.f};
    if (name=="wood-range") return {v.name,at(focus+glm::dvec2(40.,134.),238.),at(focus+glm::dvec2(-74.,-320.),16.),72.f};
    return {v.name,at(focus,1.65),at(focus+glm::dvec2(.65,-12.),1.4),74.f};
}

}
