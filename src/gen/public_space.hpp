#pragma once
#include "gen/tree_habitat.hpp"

#include "gen/square.hpp"
#include "gen/plants.hpp"
#include "rng.hpp"
#include "regional_style.hpp"
#include "gen/city_ground.hpp"

#include <optional>

namespace gen {

std::optional<float> plazaFloor(const terrain::Island& land,const town::Plot& p);
void marketStall(MeshBuilder& m,float x,float y,float z,int index,int lod);
void outdoorCafe(MeshBuilder& m,float x,float y,float z,int lod);
void addPublicSpace(MeshBuilder& m,const terrain::Island& land,const town::Plot& p,glm::dvec2 origin,int lod,
                    bool collision=false,const fire::Cell* damage=nullptr);

template<class Context>
void plantPublicSpace(Context& c,const town::Plot& p) {
    using Site=town::PublicSite;
    const auto h=p.size*.5;
    Rng r(rng::hash(p.seed,0xF017));
    const auto plant=[&](Model model,double x,double z,float scale) {
        c.put(model,onPlot(p,{x,z}),r,scale);
    };
    if (p.site==Site::Mall) {
        for (double side : {-1.,1.})
            for (double x=8.; x<h.x-2.; x+=9.) plant(Model::PalmB,x*side,h.y-2.8,.94f);
    } else if (p.site==Site::Garden) {
        for (double x=5.;x<h.x-2.;x+=7.) for (double z=5.;z<h.y-2.;z+=7.)
            for (double a : {-1.,1.}) for (double b : {-1.,1.}) {
                const double u=x*a+r.uniform(-1,1),v=z*b+r.uniform(-1,1);
                if (r.chance(.76f)) plant(townTree(r, c.plan, p.centre),u,v,.95f);
                if (c.bushes) plant(Model::BushB,u+1,v+1,1.3f);
            }
    } else if (p.site==Site::Paseo || p.site==Site::Plaza) {
        const bool hall=plazaFloor(c.plan.island(),p).has_value();
        const double edge=p.site==Site::Paseo?4.6:h.y-3.;
        for (double z : {-edge,edge}) for (double x=-h.x+4.;x<=h.x-3.;x+=9.) {
            if (std::abs(x)<3. || (hall && z<0.)) continue;
            const bool paseo=p.site==Site::Paseo;
            if(paseo && std::abs(x)<6.) continue;
            const bool palms=paseo && (town::mediterraneanSun(c.plan,p.centre)>.5f || c.plan.island().shore(p.centre)<1550.);
            plant(palms ? Model::PalmA : Model::BroadleafA,x,z,paseo?.64f:.88f);
            if (c.bushes) plant(Model::BushC,x+1.,z,.85f);
        }
    }
}



template<class Context>
void avenueGroves(Context& c) {
    const auto middle=c.origin+grid::kCellSize*.5;
    if (town::mediterraneanSun(c.plan,middle)<.5f || !pavedDistrict(c.plan.metro().district(middle))) return;
    for (int dz=-1;dz<=1;++dz) for (int dx=-1;dx<=1;++dx) {
        const auto plots=c.plan.plotsAt({c.cell.x+dx,c.cell.z+dz});
        for (const auto& ref : plots.plots)
            if (ref.plot->site!=town::PublicSite::None || ref.plot->parking!=town::ParkingUse::None)
                c.squares.push_back(*ref.plot);
    }
    Rng r(rng::hash(c.plan.seed(),0x691A,c.cell.x,c.cell.z));
    for (int i=0;i<220;++i) {
        const auto p=c.origin+grid::kCellSize*glm::dvec2(r.uniform(),r.uniform());
        if (c.onSquare(p,4.) || !c.clear(p,17.,4.f) || c.plan.waterReserved(p,6.) ||
            c.plan.nearRail(p,8.) || c.plan.onAirfield(p,20.) || c.plan.onHarbour(p,10.) ||
            c.plan.parkCoverage(p)>.1f || c.plan.island().ground(p)<2.) continue;
        c.put(townTree(r, c.plan, p),p,r,1.12f);
    }
}

}
