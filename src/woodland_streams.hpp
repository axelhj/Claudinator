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
    if (plan.frame().streaming) {
        const double nozzle=rng.uniform(1.2f,2.1f);
        for (int i=0;i<10;++i)
            path[i].halfWidth=glm::mix(nozzle,path[i].halfWidth,glm::smoothstep(0.,10.,double(i)));
    }
    const std::size_t last=path.size()-1;
    path[last-1].halfWidth+=1.35;
    path[last].halfWidth+=3.5;
    for (std::size_t i=1;i<path.size();++i)
        result.push_back({rng::hash(seed,0xBB01,i),path[i-1],path[i],terrain::Watercourse::Stream});
}

// Smaller seeps need no broad forest valley. Follow the local grade
// down to a terminal pool, allowing only shallow cuts on the inside of a
// bend. Confining each rill to one survey cell prevents intersecting
// channels or different water levels after a neighbouring window loads.
inline constexpr double spacing=2048.;
inline void brook(const Plan& plan,const pond_sites::Clearances& mask,glm::ivec2 cell,
                  std::vector<terrain::RiverReach>& result) {
    const auto& land=plan.island();
    const auto seed=rng::hash(plan.seed(),0x4B57,cell.x,cell.y);
    // Not every suitable slope has a spring. The yield is calibrated
    // against the same seed and provinces before the terrain changes.
    if (!Rng(rng::hash(seed,0x575)).chance(.554f)) return;
    Rng rng(seed);
    const auto centre=(Point(cell)+.5)*spacing;
    const auto spring=centre+Point{rng.uniform(-.28f,.28f),rng.uniform(-.28f,.28f)}*spacing;
    const auto usable=[&](Point p) {
        const auto d=glm::abs(p-centre);
        return std::max(d.x,d.y)<spacing*.5-70. && pond_sites::ruralTile(plan,p,65.) &&
               mask.clear(p,51.) && !plan.onAirfield(p,180.) && !plan.onHarbour(p,150.) &&
               !plan.waterReserved(p,68.);
    };
    if (!usable(spring)) return;
    const double h=land.groundBeforeRoadCuts(spring);
    if (h<6. || h>1500.) return;
    const Point fall(h-land.groundBeforeRoadCuts(spring+Point(92.,0.)),
                     h-land.groundBeforeRoadCuts(spring+Point(0.,92.)));
    const double grade=glm::length(fall)/92.;
    if (grade<.002 || grade>.16) return;
    const double stride=rng.uniform(35.f,52.f);
    const int count=rng.range(8,16);
    const double width=rng.uniform(2.85f,4.4f);
    std::array<terrain::RiverPoint,17> path;
    path[0]={spring,h-.55,rng.uniform(1.05f,1.8f)};
    auto along=fall/(grade*92.);
    int last=0;
    for (int i=1;i<=count;++i) {
        const auto& from=path[last];
        const auto axis=province::rivers::rotate(along,rng.uniform(-.39f,.39f));
        const auto p=from.position+axis*stride;
        const double y=land.groundBeforeRoadCuts(p);
        const double surface=std::min(from.surface-.0006*stride,y-.57);
        if (surface<2.8 || y-surface>2.65 || from.surface-surface>stride*.113 || !usable(p)) break;
        const double cut=land.groundBeforeRoadCuts((p+from.position)*.5)-.5*(surface+from.surface);
        if (cut<-.2 || cut>3.) break;
        const double t=glm::smoothstep(0.,.65*count,double(i));
        path[++last]={p,surface,glm::mix(path[0].halfWidth,width,t)*rng.uniform(.89f,1.11f)};
        along=axis;
    }
    if (last<6 || path[0].surface-path[last].surface<.85) return;
    path[last-1].halfWidth+=1.2;
    path[last].halfWidth+=3.8;
    for (int i=1;i<=last;++i)
        result.push_back({rng::hash(seed,i),path[i-1],path[i],terrain::Watercourse::Stream});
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
    if (plan.frame().streaming) {
        for (const auto& row:rows) mask.protectStreams(row);
        const auto [first,last]=province::range(plan.frame(),spacing,{});
        const auto start=rows.size();
        rows.resize(start+std::max(0,last.y-first.y));
        planBatch<8,1>(rows.size()-start,[&](std::size_t row) {
            for (int x=first.x;x<last.x;++x) {
                if (job && job->cancelled()) return;
                brook(plan,mask,{x,first.y+int(row)},rows[start+row]);
            }
        });
        if (job) job->check();
    }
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
