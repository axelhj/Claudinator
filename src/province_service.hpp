#pragma once

#include "province_tracks.hpp"

namespace town::province::rail {

struct Zone {
    const Sketch& area;
    std::vector<Halt> stops;
};

// Opposing tracks share a centreline. Each has a platform and a turnout
// facing the village street between them. The gentle approach at a chart
// boundary is the same when either neighbour enters or leaves the window.
inline constexpr double spacing=235.;
struct Section {
    std::vector<Axis> spine;
    std::vector<std::pair<std::size_t,Halt>> stops;
    bool enters=false,leaves=false;

    bool arc(const Survey& survey,Axis a,Axis b,double approach,double exit) {
        const auto p=a.point+a.along*approach,q=b.point-b.along*exit;
        const double length=glm::distance(q,p);
        if (length<6400. || glm::dot(q-p,a.along)<1500. || glm::dot(q-p,b.along)<1500.) return false;
        if (spine.empty()) spine.push_back(a);
        const auto start=spine.size();
        const double lead=std::min(length*.36,22000.);
        const auto u=p+a.along*lead,v=q-b.along*lead;
        const int count=std::max(32,int(std::ceil(length/350.)));
        for (int i=0;i<=count;++i) {
            const double t=double(i)/count;
            const auto x=glm::mix(u,v,t);
            const auto left=glm::mix(glm::mix(p,u,t),x,t),right=glm::mix(x,glm::mix(v,q,t),t);
            if (glm::distance(left,right)<1.) return false;
            spine.push_back({glm::mix(left,right,t),glm::normalize(right-left)});
        }
        spine.push_back(b);
        spine[start-1].pin=spine[start].pin=true;
        spine[spine.size()-2].pin=spine.back().pin=true;
        for (auto k=start;k<spine.size();++k) {
            const auto prev=spine[k-1],next=spine[k];
            const auto delta=next.point-prev.point;
            for (double offset:{-spacing,spacing}) {
                const auto from=prev.point+side(prev.along)*offset,to=next.point+side(next.along)*offset;
                if (glm::dot(to-from,delta)<.58*glm::dot(delta,delta) || !survey.dry(from,to,24.,350.)) return false;
            }
        }
        return true;
    }

    bool turnaround(const Survey& survey,bool first) const {
        auto end=first ? spine.front() : spine.back();
        if (first) end.along=-end.along;
        Loop loop;
        const auto start=end.point+side(end.along)*spacing;
        loop.append(start);
        loop.bend(end,-spacing,spacing,-1.);
        loop.append(end.point-side(end.along)*spacing);
        for (std::size_t k=1;k<loop.pts.size();++k)
            if (!survey.dry(loop.pts[k-1],loop.pts[k],24.,100.)) return false;
        return true;
    }

    void join(const Section& more) {
        const auto first=spine.empty()?0u:1u;
        const auto before=spine.size()-first;
        if (!first) enters=more.enters;
        leaves=more.leaves;
        for (const auto& [i,stop]:more.stops) stops.emplace_back(before+i,stop);
        spine.insert(spine.end(),more.spine.begin()+first,more.spine.end());
    }
};

inline Section surveyLine(const Plan& plan,const Zone& zone,Point dir) {
    std::optional<Axis> start,end;
    for (const auto& g:zone.area.outlets) if (g.rail) {
        if (g.outward==-dir) start=Axis{g.at,dir};
        if (g.outward==dir) end=Axis{g.at,dir};
    }
    if (!start && !end) return {};
    const Survey survey(plan.island(),zone.area,plan.airfields());
    const auto middle=centre(zone.area.key);
    const auto score=[&](Halt stop) {
        const auto distance=[&](const auto& edge) {
            return glm::distance(stop.at,edge ? edge->point : middle);
        };
        // Through-running on a reasonably direct alignment, with a bias
        // towards useful small local stops in preference to city centres.
        return distance(start)+distance(end)+glm::distance(stop.at,middle)*.12+
               (stop.population>=3000 ? 11000. : 0.);
    };
    auto candidates=zone.stops;
    std::stable_sort(candidates.begin(),candidates.end(),[&](auto a,auto b){return score(a)<score(b);});
    for (const auto& stop:candidates) {
        Section s;
        const Axis station{stop.at,dir};
        if (start && !s.arc(survey,*start,station,1800.,600.)) continue;
        if (!start) s.spine.push_back(station);
        s.stops.emplace_back(s.spine.size()-1,stop);
        if (end && !s.arc(survey,station,*end,600.,1800.)) continue;
        s.enters=bool(start);
        s.leaves=bool(end);
        if (!start && !s.turnaround(survey,true)) continue;
        if (!end && !s.turnaround(survey,false)) continue;
        return s;
    }
    // Wilderness need not break a service between inhabited regions.
    if (start && end) {
        Section s;
        if (s.arc(survey,*start,*end,1800.,1800.)) {
            s.enters=s.leaves=true;
            return s;
        }
    }
    return {};
}

// Sample each fixed approach and the section between a pair of boundary
// gates independently. Adding the next province must not change the
// sampling phase (and hence the height) at the active crossing.
inline Railway sample(const Loop& loop,const std::vector<std::size_t>& pins,
                      std::vector<std::pair<std::size_t,Halt>>& stops) {
    Railway line;
    line.step=22.;
    std::size_t prior=0;
    auto stop=stops.begin();
    for (auto k:pins) {
        if (k==prior) continue;
        const double length=loop.arc[k]-loop.arc[prior];
        const auto count=std::max<std::size_t>(1,std::size_t(std::round(length/line.step)));
        auto j=prior;
        if (stop!=stops.end() && stop->first==prior) {
            stop->first=line.pts.size();
            ++stop;
        }
        for (std::size_t i=0;i<count;++i) {
            const double s=loop.arc[prior]+length*double(i)/count;
            while (j+1<k && loop.arc[j+1]<s) ++j;
            const auto t=(s-loop.arc[j])/(loop.arc[j+1]-loop.arc[j]);
            line.pts.push_back(glm::mix(loop.pts[j],loop.pts[j+1],t));
        }
        prior=k;
    }
    return line;
}

inline void service(const Plan& plan,LocalRail& net,const Section& route) {
    if (route.stops.size()<2) return;
    auto axis=route.spine;
    // Keep a return loop inside the visible part of the survey. When a
    // window advances these temporary termini are already far behind.
    if (route.enters) axis.front().point+=axis.front().along*1100.;
    if (route.leaves) axis.back().point-=axis.back().along*1100.;
    Loop loop;
    std::vector<std::pair<std::size_t,Halt>> stops;
    std::vector<std::size_t> pins;
    auto next=route.stops.begin();
    for (std::size_t k=0;k<axis.size();++k) {
        loop.append(axis[k].point+side(axis[k].along)*spacing);
        if (axis[k].pin) pins.push_back(loop.pts.size()-1);
        if (next!=route.stops.end() && next->first==k) {
            stops.emplace_back(loop.pts.size()-1,next->second);
            ++next;
        }
    }
    loop.bend(axis.back(),-spacing,spacing,-1.);
    for (std::size_t k=axis.size();k-->0;) {
        loop.append(axis[k].point-side(axis[k].along)*spacing);
        if (axis[k].pin) pins.push_back(loop.pts.size()-1);
        if (next!=route.stops.begin() && (next-1)->first==k) {
            --next;
            stops.emplace_back(loop.pts.size()-1,next->second);
        }
    }
    loop.bend({axis.front().point,-axis.front().along},-spacing,spacing,-1.);
    loop.append(loop.pts.front());
    pins.push_back(loop.pts.size()-1);
    auto line=sample(loop,pins,stops);
    regional::running::Guide guide;
    for (const auto& [k,stop]:stops) {
        const auto s=line.step*k;
        line.stations.push_back({s,stop.town,-1});
        regional::running::Anchor platform{line.pts[k],line.dir(s),stop.town,-1};
        platform.walk.to=stop.at;
        platform.walk.road=stop.road;
        guide.stops.emplace_back(k,platform);
    }
    regional::running::add(plan,net,std::move(line),guide);
}

inline void throughServices(const Plan& plan,const std::vector<Zone>& zones,LocalRail& net) {
    for (Key direction:{Key(1,0),Key(0,1)}) {
        const Key across(direction.y,direction.x);
        for (int row=-1;row<=1;++row) {
            Section line;
            for (int along=-1;along<=1;++along) {
                const auto key=plan.frame().province+direction*along+across*row;
                const auto zone=std::find_if(zones.begin(),zones.end(),[&](const auto& z){return z.area.key==key;});
                const auto piece=zone==zones.end() ? Section{} : surveyLine(plan,*zone,Point(direction));
                if (!line.spine.empty() && (!line.leaves || !piece.enters ||
                       line.spine.back().point!=piece.spine.front().point)) {
                    service(plan,net,line);
                    line={};
                }
                if (!piece.spine.empty()) line.join(piece);
            }
            service(plan,net,line);
        }
    }
}

}
