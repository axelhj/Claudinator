#pragma once

#include "district_view.hpp"

namespace views {

// Compare the wide street survey and an oblique corner of the same
// neighbourhood. Restrict the search to a few populated city centres.
inline View boroughView(View view,const town::Plan& plan) {
    double best=0.;
    const bool near=std::string_view(view.name)=="district-borough-corner";
    for (const auto& city:plan.metro().metros()) {
        for (auto off:{glm::ivec2(0),{0,1},{-1,0},{1,0},{0,-1}}) {
            const auto tile=plan.layout(town::layoutAt(city.centre)+off);
            if (!tile) continue;
            const auto& hoods=tile->hoods;
            int members=0;
            glm::dvec2 mean{},axis{};
            for (const auto& h:hoods) if (h.borough) {
                ++members;
                mean+=h.centre;
                axis=h.u();
            }
            if (members<5) continue;
            const auto centre=mean/double(members);
            const auto level=plan.island().ground(centre);
            const glm::dvec2 side(-axis.y,axis.x);
            int shapes=0;
            const town::Plot* corner=nullptr;
            double merit=-1.e6;
            for (const auto& p:tile->plots) {
                if (p.hood<=0 || !hoods[p.hood].borough || !p.outline.angular()) continue;
                ++shapes;
                const double rank=60.*p.cornerShop+std::min(p.size.x,30.)-glm::distance(p.centre,centre)*.08;
                if (rank>merit) corner=&p,merit=rank;
            }
            const double score=members*20.+shapes;
            if (score<=best || !corner) continue;
            best=score;
            if (near) {
                const auto p=corner->centre;
                const double h=plan.island().ground(p);
                view=districts::camera(view,plan,p+corner->front*95.+corner->right()*47.,h+99.,p,h+8.,63.f);
            } else {
                const auto eye=centre+side*436.+axis*81.;
                view=districts::camera(view,plan,eye,level+1100.,centre,level+6.,63.f);
            }
        }
        if (best>=325.) break;
    }
    return view;
}

} // namespace views
