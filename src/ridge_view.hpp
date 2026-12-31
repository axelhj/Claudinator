#pragma once

#include "mountain_grade.hpp"
#include "views.hpp"

namespace views {

inline View ridgePassView(View v,const town::Plan& plan) {
    using Point=glm::dvec2;
    const auto& net=plan.roads();
    const auto& land=plan.island();
    const std::string_view name=v.name;
    const bool shoulder=name=="ridge-shoulder";
    const bool highway=name=="ridge-highway" || name=="ridge-pier" || shoulder;
    const bool bearing=name=="bearing-joint" || name=="ridge-pier",driver=name=="bearing-road";
    const bool pier=(highway && !shoulder) || name=="ridge-viaduct" || bearing || driver,rock=name=="ridge-cut";
    const auto point=[&](Point p,double h) {
        const auto q=Point(glm::vec2(p));
        return glm::vec3(q.x,h-land.ground(q),q.y);
    };
    double best=-1.e9;
    const auto visible=[&](Point eye,double y,Point at,double target) {
        for (int k=1;k<32;++k) {
            const double t=k/32.;
            if (land.ground(glm::mix(eye,at,t))+.7>glm::mix(y,target,t)) return false;
        }
        return true;
    };
    const auto aim=[&](double score,Point eye,double y,Point at,double target,float fov) {
        const auto altitude=y-land.ground(eye);
        if (pier) score-=std::max(0.,altitude-155.)*.68;
        if (score<=best || altitude<1.2 || !visible(eye,y,at,target)) return;
        best=score;
        v={v.name,point(eye,y),point(at,target),fov};
    };
    for (std::size_t id=0;id<net.roads.size();++id) {
        const auto& r=net.roads[id];
        const auto& path=r.pts;
        if (highway) {
            if (r.kind!=town::RoadKind::Highway || !r.continental || !r.grade || r.town>=0 || path.size()<2) continue;
        } else if (!town::engineeredPass(r) || path.size()<80) continue;
        std::vector<double> arc{0.};
        arc.reserve(path.size());
        for (std::size_t k=1;k<path.size();++k) arc.push_back(arc.back()+glm::distance(path[k],path[k-1]));
        if (shoulder) {
            for (double s=96.;s+96.<arc.back();s+=96.) {
                const auto k=std::size_t(std::upper_bound(arc.begin(),arc.end(),s)-arc.begin());
                const auto d=glm::normalize(path[k]-path[k-1]),side=Point(-d.y,d.x);
                const auto p=path[k-1]+d*(s-arc[k-1]);
                const auto h=r.gradeAt(s),cut=land.groundBeforeRoadCuts(p)-h;
                if (cut<12. || cut<=best) continue;
                for (double sign:{-1.,1.}) for (double direction:{-1.,1.}) {
                    const auto eye=p+side*(sign*112.)+d*(direction*245.);
                    aim(cut,eye,h+115.+cut,p,h+6.,58.f);
                }
            }
            continue;
        }
        if (pier) {
            for (const auto& deck:net.viaducts) {
                if (deck.road!=id || deck.piers.empty()) continue;
                if (highway && (!deck.crossing || deck.river || !deck.under.empty())) continue;
                auto s=deck.piers[deck.piers.size()/2];
                if (highway) {
                    double rise=0.;
                    for (auto station:deck.piers) {
                        const auto end=std::size_t(std::lower_bound(arc.begin(),arc.end(),station)-arc.begin());
                        if (!end || end>=arc.size()) continue;
                        const auto at=glm::mix(path[end-1],path[end],(station-arc[end-1])/(arc[end]-arc[end-1]));
                        const auto drop=r.gradeAt(station)-land.ground(at);
                        if (drop>rise) { rise=drop; s=station; };
                    }
                }
                const auto k=std::size_t(std::lower_bound(arc.begin(),arc.end(),s)-arc.begin());
                const auto d=glm::normalize(path[k]-path[k-1]),side=Point(-d.y,d.x);
                const auto p=path[k-1]+d*(s-arc[k-1]);
                const auto h=r.gradeAt(s),drop=h-land.ground(p),len=deck.a1-deck.a0;
                const auto reach=highway ? glm::clamp(.4*len,110.,390.) : glm::clamp(.65*len,85.,245.);
                const double score=drop+.086*std::min(len,365.)+h*.015;
                if (driver) {
                    if (deck.s1-deck.s0<55.) continue;
                    const auto roadPoint=[&](double station) {
                        const auto i=std::size_t(std::lower_bound(arc.begin(),arc.end(),station)-arc.begin());
                        return glm::mix(path[i-1],path[i],(station-arc[i-1])/(arc[i]-arc[i-1]));
                    };
                    for (double dir:{-1.,1.}) {
                        const double from=dir<0. ? deck.s1-4. : deck.s0+4.,to=from+dir*27.;
                        const auto a=roadPoint(from),b=roadPoint(to);
                        const auto tangent=glm::normalize(roadPoint(from+dir)-a);
                        const auto eye=a+Point(-tangent.y,tangent.x)*1.52;
                        aim(score,eye,r.gradeAt(from)+1.42,b,r.gradeAt(to)+1.22,66.f);
                    }
                    continue;
                }
                for (double sign:{-1.,1.}) for (double dir:{-1.,1.}) {
                    const auto offset=side*sign+d*(dir*(highway ? 1.08 : .51));
                    if (bearing) {
                        if (highway) aim(score,p+offset*34.,h-.57*drop,p,h-.23*drop,59.f);
                        else aim(score,p+offset*23.,h-8.3,p,h-3.1,55.f);
                        continue;
                    }
                    const auto eye=p+reach*offset;
                    aim(score,eye,h+.16*reach,p,h-.21*drop,58.f);
                    aim(score-9.,eye,h+.56*reach,p,h-.19*drop,61.f);
                }
            }
            continue;
        }
        for (std::size_t k=38;k+38<path.size();k+=6) {
            const auto p=path[k];
            const auto h=r.gradeAt(arc[k]);
            const auto d=glm::normalize(path[k+6]-path[k-6]),side=Point(-d.y,d.x);
            const auto a=glm::normalize(path[k]-path[k-14]),b=glm::normalize(path[k+14]-path[k]);
            const double turn=1.-glm::dot(a,b);
            if (rock) {
                const double cut=land.groundBeforeRoadCuts(p)-h;
                if (cut<5. || cut>29.) continue;
                for (int dir:{-1,1}) {
                    const auto i=std::size_t(int(k)-dir*7);
                    aim(h*.08+turn*28.-std::abs(cut-13.),path[i],r.gradeAt(arc[i])+3.4,p,h+1.6,67.f);
                }
            } else {
                for (double sign:{-1.,1.}) {
                    const auto eye=p+side*(sign*128.)-d*94.;
                    const double score=h+std::min(1.2,turn)*147.;
                    const auto summit=[&](double rank,double y,float fov) {
                        if (rank<=best) return;
                        for (int step=-8;step<=8;step+=2) {
                            const auto j=std::size_t(int(k)+step);
                            if (!visible(eye,y,path[j],r.gradeAt(arc[j])+.35)) return;
                        }
                        aim(rank,eye,y,p,h+3.1,fov);
                    };
                    summit(score,h+74.,62.f);
                    summit(score-35.,h+122.,64.f);
                }
            }
        }
    }
    return best<=-1.e9 ? mountainView(v,land) : v;
}

}
