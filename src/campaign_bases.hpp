#pragma once

#include "province_survey.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace town::province {

// The local campaign needs two usable runways even when the start is in
// a single district. Keep civilian airfields and their random draws intact.
inline bool campaignBases(const terrain::Island& land,Sketch& area,std::vector<Airfield>& fields,
                          const auto& runway) {
    const auto city=std::max_element(area.settlements.begin(),area.settlements.end(),
        [](const auto& a,const auto& b){return a.population<b.population;});
    if (city==area.settlements.end()) return false;
    const auto hub=city->centre;
    std::vector<Point> bases;
    for (const int index:area.airfields) {
        const auto& f=fields[index];
        if (f.military && glm::distance(f.centre,hub)<30000.) bases.push_back(f.centre);
    }
    Rng r(rng::hash(area.id,0xF17E));
    for (int i=0;i<1024 && bases.size()<2;++i) {
        const double angle=r.uniform(0.f,6.283185f);
        const Point dir{std::cos(angle),std::sin(angle)};
        if (i<160 && !bases.empty() && glm::dot(dir,glm::normalize(bases.front()-hub))>-.2) continue;
        const double low=std::max(6200.,city->bypass.radius+1800.);
        const auto p=hub+dir*double(r.uniform(float(low),i<160 ? 19000.f : 29800.f));
        const auto delta=glm::abs(p-centre(area.key));
        if (std::max(delta.x,delta.y)>span*.5-5200. || land.shore(p)<1650.) continue;
        if (std::any_of(area.settlements.begin(),area.settlements.end(),[&](const auto& s){
            return glm::distance(s.centre,p)<std::max(2750.,s.bypass.radius+1650.);
        }) || std::any_of(area.airfields.begin(),area.airfields.end(),[&](int k){
            return glm::distance(fields[k].centre,p)<(fields[k].military?8800.:5500.);
        })) continue;
        Airfield a;
        a.military=true;
        a.town=-1;
        a.length=kBaseLength;
        a.width=kBaseWidth;
        a.centre=p;
        const double course=r.uniform(0.f,3.141593f);
        for (int j=0;j<4;++j) {
            const double yaw=course+j*.7853981634;
            a.along={std::cos(yaw),std::sin(yaw)};
            a.side={-a.along.y,a.along.x};
            if (!runway(land,a)) continue;
            area.airfields.push_back(int(fields.size()));
            fields.push_back(a);
            bases.push_back(p);
            break;
        }
    }
    return bases.size()>=2;
}

}
