#pragma once

#include "views.hpp"
#include "gen/forest.hpp"

namespace views {
inline View streamView(View v,const town::Plan& plan) {
    const auto& land=plan.island();
    const auto& water=land.watershed();
    const auto reaches=water.reaches();
    const bool bank=std::string_view(v.name)=="stream-bank";
    double best=-1e9;
    for (std::size_t k=5;k+8<reaches.size();k+=3) {
        const auto& r=reaches[k];
        if (r.kind!=terrain::Watercourse::Stream || r.from.surface>560.) continue;
        const auto p=r.from.position, a=reaches[k-5].from.position, b=reaches[k+8].from.position;
        if (glm::distance(p,a)>106. || glm::distance(p,b)>169. || glm::distance(a,b)<135.) continue;
        const double drop=reaches[k-5].from.surface-reaches[k+8].from.surface;
        if (drop>12.) continue;
        const auto side=water.bankOffset(k,0.);
        const auto along=glm::normalize(b-a);
        const auto across=glm::dvec2(-along.y,along.x);
        double lo=0.,hi=0.;
        for (std::size_t j=k-5;j<=k+8;++j) {
            const double d=glm::dot(reaches[j].from.position-a,across);
            lo=std::min(lo,d);
            hi=std::max(hi,d);
        }
        const double score=std::min(-lo,hi)*1.5+(hi-lo)*.42+1.6*r.from.halfWidth-.47*drop;
        if (score<best-12.) continue;
        const double woods=gen::forestDensity(plan,p+across*54.)+gen::forestDensity(plan,p-across*54.);
        const double rank=score+6.*woods;
        if (woods<.39 || rank<=best) continue;
        if (!bank) {
            const auto eye=p+across*55.-along*64.;
            const auto aim=glm::mix(p,b,.15);
            v.pos={float(eye.x),float(r.from.surface+126.-land.ground(eye)),float(eye.y)};
            v.target={float(aim.x),float(r.from.surface-land.ground(aim)),float(aim.y)};
            best=rank;
            continue;
        }
        // Look along open water, with a damp near bank on one side.
        const auto focus=reaches[k+1].from.position;
        for (double sign:{-1.,1.}) {
            const auto eye=p+side*(1.28*sign);
            const auto middle=glm::mix(eye,focus,.37);
            const auto sample=water.sample(middle);
            if (!sample || sample->signedBankDistance>-1.) continue;
            v.pos={float(eye.x),2.3f,float(eye.y)};
            v.target={float(focus.x),float(reaches[k+1].from.surface+1.15-land.ground(focus)),float(focus.y)};
            best=rank;
            break;
        }
    }
    return best<0. ? ridgeCountryView(v,land) : v;
}
}
