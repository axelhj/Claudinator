#pragma once

#include "district_view.hpp"
#include "gen/stop_clearance.hpp"

namespace views {

// Follow the largest receiving valley with a clear approach to the
// lake. Both angles look downstream and use the actual river grade.
inline View basinView(View view,const town::Plan& plan) {
    const bool wide=std::string_view(view.name)=="river-basin";
    const auto& land=plan.island();
    const auto reaches=land.watershed().reaches();
    double best=0.;
    std::size_t steps=0;
    for (std::size_t i=0;i<reaches.size();++i) {
        const auto& r=reaches[i];
        if (r.kind!=terrain::Watercourse::Stream || glm::distance(r.from.position,r.to.position)<100.) continue;
        steps=i>0 && reaches[i-1].to.position==r.from.position ? steps+1 : 1;
        if (steps<14 || (i+1<reaches.size() && reaches[i+1].from.position==r.to.position)) continue;
        const auto* lake=land.ponds().at(r.to.position,25.);
        if (!lake) continue;
        const auto d=glm::normalize(r.to.position-lake->centre);
        const auto side=glm::dvec2(-d.y,d.x);
        const auto& bank=reaches[i-(wide ? 7 : 4)].from;
        const auto eye=bank.position+side*(wide ? 365. : 97.);
        const auto aim=wide ? lake->centre : reaches[i-2].to.position;
        const double level=bank.surface+(wide ? 785. : 121.);
        const double target=wide ? lake->surface : reaches[i-2].to.surface;
        if (land.ground(eye)+32.>level || land.ground(glm::mix(eye,aim,.5))+25.>(level+target)*.5) continue;
        const double score=steps+lake->half.y*.08+bank.halfWidth;
        if (score>best) {
            view=districts::camera(view,plan,eye,level,aim,target,wide ? 68.f : 56.f);
            best=score;
        }
    }
    return view;
}

// The survey includes canonical market blocks and surrounding streamed
// suburbs. Frame the actual civic plot or office quadrangle used in play.
inline View provinceView(View view,const town::Plan& plan) {
    using Point=glm::dvec2;
    if (std::string_view(view.name)=="road-services") {
        for (auto& site:plan.stops()) {
            const auto p=site.centre;
            if (plan.roads().roads[site.road].kind!=town::RoadKind::Highway ||
                !gen::stopClear(plan,site,grid::cellAt(p.x,p.y))) continue;
            const Point eye=p+site.front*96.+Point(site.front.y,-site.front.x)*52.;
            return districts::camera(view,plan,eye,site.base+38.,p+site.front*6.,site.base+3.,62.f);
        }
    }
    const bool business=std::string_view(view.name)=="campus";
    const auto& hoods=plan.hoods();
    struct Places {
        const town::Plot* square=nullptr;
        const town::Plot* garden=nullptr;
        int civic=0,offices=0;
    };
    std::vector<Places> blocks(hoods.size());
    for (const auto& p:plan.plots()) {
        if (std::size_t(p.hood)>=blocks.size()) continue;
        auto& b=blocks[p.hood];
        if (p.square) b.square=&p;
        if (p.civic) ++b.civic;
        if (p.site==town::PublicSite::Garden) b.garden=&p;
        if (p.zone==grid::Zone::Office && p.parking==town::ParkingUse::None && !p.park) ++b.offices;
    }
    const auto market=[&](const town::Plot& p) {
        const Point eye=p.centre+p.front*53.+p.right()*16.;
        const Point aim=p.centre-p.front*22.;
        const double level=plan.island().ground(p.centre);
        return districts::camera(view,plan,eye,level+36.,aim,level+5.,68.f);
    };
    const auto quad=[&](Point focus,Point front,double width) {
        const Point side(front.y,-front.x);
        const Point eye=focus+(front*.91+side*.32)*width;
        const double level=plan.island().ground(focus);
        return districts::camera(view,plan,eye,level+.72*width+6.,focus,level+12.,61.f);
    };
    double best=-1.;
    for (std::size_t i=0;i<hoods.size();++i) {
        const auto& h=hoods[i];
        const auto& block=blocks[i];
        const bool local=h.town==plan.starterTown();
        if (business) {
            if (h.zone!=grid::Zone::Office || !block.offices) continue;
            const auto score=block.offices+80.*local+190.*bool(block.garden);
            if (score<=best) continue;
            const Point at=block.garden ? glm::mix(h.centre,block.garden->centre,.69) : h.centre;
            view=quad(at,h.v(),std::clamp(h.reach*.54,145.,196.));
            best=score;
        } else if (block.square) {
            const double score=1.+30.*local+5.*block.civic;
            if (score<=best) continue;
            view=market(*block.square);
            best=score;
        }
    }
    // Some compact tropical settlements have a market but no office park.
    if (best<0.) view=quad(plan.startCentre(),{0.,1.},315.);
    return view;
}

} // namespace views
