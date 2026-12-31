#pragma once

#include "gen/forest.hpp"
#include "planning_batch.hpp"
#include "pond_sites.hpp"
#include "province_rivers.hpp"

namespace town::streams {

using Point=glm::dvec2;

inline void trace(const Plan& plan,const pond_sites::Clearances& mask,Point spring,
                  std::uint64_t seed,std::vector<terrain::RiverReach>& result) {
    const auto& land=plan.island();
    if (land.shore(spring)<270. || !pond_sites::ruralTile(plan,spring,50.) ||
        land.massif().reserves(spring,150.) || !mask.clear(spring,68.) ||
        !land.watershed().reachesNear(spring).empty() || gen::forestDensity(plan,spring)<.17f) return;
    const auto usable=[&](Point p) {
        return mask.clear(p,43.) && !plan.waterReserved(p,44.) && !plan.onAirfield(p,172.) &&
               !plan.onHarbour(p,135.) && land.shore(p)>94. && pond_sites::ruralTile(plan,p,52.);
    };
    Rng rng(seed);
    const double h=land.groundBeforeRoadCuts(spring);
    if (h<6. || h>790. || !usable(spring)) return;
    double best=0., bearing=0.;
    const double phase=rng.uniform(-3.14f,3.14f);
    const auto unit=[](double a) { return Point(std::cos(a),std::sin(a)); };
    for (int j=0;j<10;++j) {
        const double a=phase+j*(std::numbers::pi/5.);
        const auto d=unit(a);
        const double slope=(h-land.groundBeforeRoadCuts(spring+d*170.))/170.;
        if (slope<.0009 || slope>.13) continue;
        const double score=1.-std::abs(.036-slope)*8.+rng.uniform(-.135f,.135f);
        if (score>best) best=score,bearing=a;
    }
    if (!best) return;

    constexpr double stride=21.;
    const int count=rng.range(38,101);
    const double wave=rng.uniform(58.f,112.f), width=rng.uniform(3.9f,4.95f);
    std::vector<terrain::RiverPoint> path{{spring,h-.55,width*.97}};
    int woods=0;
    for (int i=1;i<=count;++i) {
        const auto& from=path.back();
        const double arc=i*stride;
        const double wiggle=.58*std::sin(arc/wave+phase+.55*std::sin(arc/183.))+
                            .21*std::sin(arc/31.+1.3*phase);
        if (i%5==1) {
            double cost=1e9, bestTurn=0.;
            for (double turn:{0.,-.19,.19}) {
                const auto probe=from.position+unit(bearing+turn)*104.;
                const double drop=from.surface-land.groundBeforeRoadCuts(probe);
                const double test=std::abs(3.65-drop)+3.*std::abs(turn);
                if (test<cost) cost=test,bestTurn=turn;
            }
            bearing+=bestTurn;
        }
        const auto p=from.position+unit(bearing+wiggle)*stride;
        if (!usable(p)) break;
        const double y=land.groundBeforeRoadCuts(p);
        const double surface=std::min(from.surface-.0006*stride,y-.57);
        if (surface<2.8 || y-surface>3.1 || from.surface-surface>stride*.113) break;
        const auto mid=.5*(p+from.position);
        const double water=.5*(surface+from.surface);
        const double cut=land.groundBeforeRoadCuts(mid)-water;
        if (cut<-.32 || cut>3.3) break;
        if (i%6==0 && gen::forestDensity(plan,p)>.145f) ++woods;
        const double pool=.47*std::sin(arc/92.+phase)+.29*std::sin(arc/31.);
        path.push_back({p,surface,std::max(4.1,width+.63*i/count+pool)});
    }
    if (path.size()<23 || woods*18<int(path.size()) || path.front().surface-path.back().surface<.85) return;
    const std::size_t last=path.size()-1;
    path[last-1].halfWidth+=1.35;
    path[last].halfWidth+=3.5;
    for (std::size_t i=1;i<path.size();++i)
        result.push_back({rng::hash(seed,0xBB01,i),path[i-1],path[i],terrain::Watercourse::Stream});
}

inline void survey(const Plan& plan,terrain::Island& land,std::span<const Railway> otherExpress,const town::Survey* job) {
    pond_sites::Clearances mask(plan,otherExpress);
    province::rivers::install(plan,mask,land,job);
    land.setPonds(placePonds(plan,mask,job));
    const auto existing=land.watershed().reaches();
    constexpr double pitch=12800.;
    const auto half=glm::min(plan.bounds().half(),Point(500000.));
    const auto extent=glm::ivec2(glm::ceil(half/pitch));
    const auto [low,high]=province::range(plan.frame(),pitch,extent);
    // Each spring sees only the river network and ponds installed
    // above. Publish completed rows in the original south-to-north
    // order so later water queries keep the same tie breaking.
    std::vector<std::vector<terrain::RiverReach>> rows(std::max(0,high.y-low.y));
    planBatch<8,1>(rows.size(),[&](std::size_t row) {
        const int z=low.y+int(row);
        for (int x=low.x;x<high.x;++x) {
            if (job && job->cancelled()) return;
            const auto seed=rng::hash(plan.seed(),0x417A65,x,z);
            Rng rng(seed);
            const auto spring=(Point(x,z)+Point{rng.uniform(.19f,.81f),rng.uniform(.19f,.81f)})*pitch;
            if (!plan.frame().streaming && (glm::length(spring)>497800. ||
                glm::any(glm::greaterThan(glm::abs(spring)+2200.,half)))) continue;
            trace(plan,mask,spring,seed,rows[row]);
        }
    });
    if (job) job->check();
    std::size_t total=existing.size();
    for (const auto& row:rows) total+=row.size();
    if (total==existing.size()) return;
    std::vector<terrain::RiverReach> combined;
    combined.reserve(total);
    combined.insert(combined.end(),existing.begin(),existing.end());
    for (const auto& row:rows) combined.insert(combined.end(),row.begin(),row.end());
    terrain::Watershed updated(std::move(combined));
    updated.retainBasins(land.watershed());
    land.setWatershed(std::move(updated));
}

}
