#pragma once

#include "regional_clearance.hpp"
#include "regional_detours.hpp"

namespace town::regional::running {

inline double longestRide(const Railway& r) {
    double shortest=r.length();
    for (std::size_t k=0;k<r.stations.size();++k) {
        const auto& a=r.stations[k];
        const auto& b=r.stations[(k+1)%r.stations.size()];
        if (a.town!=b.town) shortest=std::min(shortest,r.wrap(b.s-a.s));
    }
    return r.length()-shortest;
}

// On a single-direction railway the longest ride between two different
// stations excludes at least one interval. Keep the chosen villages and
// their surveyed approaches. Where more running distance is needed,
// favour broad curves around uneven ground on open, unoccupied legs.
struct Arc {
    std::size_t first,count;
    Point shift;
    double peak,gain,score;

    Point at(const Guide& path,std::size_t k) const {
        const double t=double(k)/count;
        const double u=t<peak ? t/peak : (1.-t)/(1.-peak);
        return path.pts[(first+k)%path.pts.size()]+shift*glm::smoothstep(0.,1.,u);
    }
};

inline std::vector<Arc> openCountry(const terrain::Island& land,const Reservations& sites,
                                    const Guide& path,const Railway& r) {
    std::vector<Arc> candidates;
    const auto n=path.pts.size();
    Rng rng(rng::hash(land.seed(),0x524A4E59));
    const auto point=[&](std::size_t i){return path.pts[i%n];};
    for (std::size_t i=0;i<path.stops.size();++i) {
        const auto j=(i+1)%path.stops.size();
        if (r.wrap(r.stations[j].s-r.stations[i].s)<61000.) continue;
        const auto start=path.stops[i].first,end=path.stops[j].first+(j?0:n);
        // Keep at least six control points either side of the platforms.
        for (auto k=start+6;k+26<end;) {
            const auto m=std::min(end-k-6,std::size_t(rng.range(26,52)));
            const auto first=k;
            k+=m;
            const auto chord=point(k)-point(first);
            const double length=glm::length(chord);
            if (length<735.*m) continue;
            const auto side=normal(chord);
            const double peak=rng.uniform(.38f,.62f),width=rng.uniform(.115f,.174f);
            Arc best{};
            for (double sign:{-1.,1.}) {
                Arc a{first,m,side*(sign*width),peak,0.,0.};
                auto prev=point(first);
                double height=land.height(prev),harsh=0.;
                for (std::size_t q=1;q<=m;++q) {
                    const auto p=a.at(path,q);
                    const auto leg=point(first+q)-point(first+q-1);
                    const double step=glm::distance(p,prev);
                    if (step<540. || step>1480. || glm::dot(leg,p-prev)<.6*glm::dot(leg,leg) ||
                        !sites.clear(prev,p,165.) || land.shore(p)<850.) break;
                    const double h=land.height(p),slope=std::abs(h-height)/step;
                    if (slope>.07) break;
                    harsh=std::max(harsh,slope);
                    a.gain+=step-glm::length(leg);
                    prev=p;
                    height=h;
                    if (q==m && a.gain>360. && a.gain<5500.)
                        a.score=a.gain/(length*(1.+harsh*15.));
                }
                if (a.score>best.score) best=a;
            }
            if (best.score>0.) candidates.push_back(best);
        }
    }
    std::stable_sort(candidates.begin(),candidates.end(),[](auto& a,auto& b){return a.score>b.score;});
    return candidates;
}

inline void extendRide(const terrain::Island& land,const Reservations& sites,const Guide& path,Railway& r) {
    const double need=4001600.-longestRide(r),space=4057000.-r.length();
    if (need<=0. || space<=0.) return;
    auto changed=path;
    double gain=0.;
    for (const auto& a:openCountry(land,sites,path,r)) {
        if (gain+a.gain>space) continue;
        for (std::size_t k=1;k<a.count;++k)
            changed.pts[(a.first+k)%path.pts.size()]=a.at(path,k);
        gain+=a.gain;
        if (gain>=need) break;
    }
    if (gain<1.) return;
    // Recheck the actual spline, including turns and self-intersections.
    // Always retain the original valid service if the survey fails.
    Point blocked{};
    Railway trial;
    if (resample(changed,sites,trial,blocked) && trial.stations.size()==r.stations.size() &&
        trial.length()<4060000. && longestRide(trial)>longestRide(r) && distinct(trial,blocked))
        r=std::move(trial);
}

}
