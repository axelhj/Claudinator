#pragma once

#include "gen/city_ground.hpp"
#include "gen/plants.hpp"
#include "gen/trails.hpp"
#include "gen/tree_habitat.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gen {

// Desert park plots already have four hedge openings. Plant rows along
// the two long sides, leaving clear paths between the opposite openings.
template<class Context>
void courtyardPalms(Context& c) {
    const auto plots=c.plan.plotsAt(c.cell);
    for (const auto& ref:plots.plots) {
        const auto& plot=*ref.plot;
        if (plot.site!=town::PublicSite::None || !isPark(plot)) continue;
        const auto half=plot.size*.5;
        if (std::min(half.x,half.y)<4.) continue;
        const auto right=plot.right();
        const int rows=std::clamp(int(half.y/6.5),1,4);
        for (int side:{-1,1}) for (int j=0;j<rows;++j) {
            Rng r(rng::hash(plot.seed,0xC047,side,j));
            const auto across=right*(side*std::clamp(half.x*.62,2.4,half.x-1.6));
            const double z=((j+.5)/rows*2.-1.)*(half.y-1.2);
            const double along=std::abs(z)<1.9 ? side*2.15 : z;
            const auto trunk=plot.centre+across+plot.front*along;
            if (!c.owns(trunk) || !c.clearOfTrees(trunk,3.8) || !c.clear(trunk,1.8)) continue;
            const auto kind=Model(int(Model::PalmA)+int(r.below(3)));
            c.put(kind,trunk,r,r.uniform(.81f,1.05f));
            if (!c.bushes) continue;
            const auto foot=trunk+right*(1.17*side);
            if (c.owns(foot) && c.clear(foot,.65)) c.put(Model::PalmettoA,foot,r,.75f);
            if (!j && half.y-std::abs(along)>3. && half.x>5. && r.chance(.35f)) {
                const auto seat=trunk+plot.front*std::copysign(1.7,along);
                if (c.owns(seat) && c.clear(seat,.81)) c.bench(seat,-right*double(side),c.plan.island().ground(seat));
            }
        }
    }
}

// Cluster mature trees along selected stretches of the undeveloped bank.
// Use angular sectors, leaving open grass between stands and clear views
// from the approaches. The same seeds own both sides of a streaming seam.
template<class Context>
void lakeGroves(Context& c) {
    const auto& land=c.plan.island();
    const bool arid=land.desert();
    if (arid) courtyardPalms(c);
    const auto& ponds=land.ponds();
    const auto middle=c.origin+grid::kCellSize*.5;
    for (auto index:ponds.near(middle)) {
        const auto& lake=ponds.all()[index];
        if (!lake.urban || lake.half.x<180. || glm::distance(middle,lake.centre)>lake.reach()+grid::kCellSize*.71) continue;
        const auto* park=c.plan.metroPark(town::layoutAt(lake.centre));
        const auto seed=rng::hash(c.plan.seed(),0x6A2D,int(lake.centre.x),int(lake.centre.y));
        const int n=int(lake.half.x*.17);
        for (int i=0;i<n;++i) {
            Rng group(rng::hash(seed,i));
            if (group.chance(arid ? .35f : .22f)) continue;
            const double angle=(i+group.uniform(.19f,.81f))*(2.*std::numbers::pi/n);
            const auto bank=lake.edge({std::cos(angle),std::sin(angle)});
            const auto axis=glm::normalize(bank-lake.centre);
            const glm::dvec2 side(-axis.y,axis.x);
            const double belt=std::min(89.,lake.reach()-glm::distance(lake.centre,bank)-11.);
            if (belt<18.) continue;
            const double offset=group.uniform(13.f,float(belt));
            const auto centre=bank+axis*offset;
            if (glm::distance(middle,centre)>grid::kCellSize*.71+34.) continue;
            const int count=group.range(3,arid ? 7 : 10);
            const auto dominant=arid ? Model::PalmA : townTree(group,c.plan,centre);
            for (int k=0;k<count;++k) {
                Rng r(rng::hash(seed,i,k));
                const auto p=centre+side*double(r.uniform(-12.f,12.f))+axis*double(r.uniform(-19.f,19.f));
                if (!c.owns(p) || glm::distance(p,lake.centre)>lake.reach()-10. ||
                    lake.bank(p)<8.7 || (park && (park->onPitch(p,6.) || onTrail(park,p,3.))) ||
                    !c.clearOfTrees(p,arid ? 4.2 : 5.) || !c.clear(p,4.,5.f)) continue;
                auto model=dominant;
                if (arid) model=Model(int(Model::PalmA)+int(r.below(3)));
                else if (r.chance(.38f)) model=Model(int(Model::BroadleafA)+int(r.below(3)));
                c.put(model,p,r,r.uniform(.79f,1.27f));
                if (!c.bushes || !r.chance(.52f)) continue;
                const auto base=p+side*double(r.uniform(1.7f,3.1f));
                const auto bush=arid ? Model::PalmettoB : r.chance(.4f) ? Model::AzaleaA : Model::BushC;
                for (int j=-1;j<=1;++j) {
                    const auto q=base+axis*(j*1.45);
                    if (c.owns(q) && c.clearOfTrees(q,.72) && c.clear(q,.8)) c.put(bush,q,r,.95f);
                }
            }
        }
    }
}

} // namespace gen
