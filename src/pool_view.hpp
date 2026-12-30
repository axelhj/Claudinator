#pragma once

#include "view_catalogue.hpp"
#include "plan.hpp"

namespace views {

// Choose a real, reproducible group of pools rather than assuming a
// particular coordinate is still wet after a change to the road network.
inline View poolCamera(View v,const town::Plan& plan) {
    const auto& land=plan.island();
    const auto* field=land.ponds().field();
    if (!field) return v;
    const auto start=glm::floor(plan.startCentre()/1024.)*1024.;
    double best=0.;
    const std::string_view name=v.name;
    terrain::Pond choice{};
    for (int z=-6;z<=6;++z) for (int x=-6;x<=6;++x) {
        const auto origin=start+glm::dvec2(x,z)*6144.;
        int count=0;
        terrain::Pond widest;
        field->visit(land,origin,1024.,[&](const auto& pond){
            ++count;
            if (pond.half.y>widest.half.y) widest=pond;
        });
        if (!count) continue;
        const double rating=(name=="pool-flight" ? 9. : 1.)*count+widest.half.x+2.*widest.half.y;
        if (rating>best) { best=rating; choice=widest; }
    }
    if (best<=0.) return v;
    const auto point=[&](glm::dvec2 p,double y) {
        return glm::vec3(float(p.x),float(choice.surface+y-land.ground(p)),float(p.y));
    };
    const auto p=choice.centre;
    const auto axis=choice.axis;
    const glm::dvec2 right(axis.y,-axis.x);
    if (name=="pool-flight") {
        v.pos=point(p+glm::dvec2(-143,230),455.);
        v.target=point(p+glm::dvec2(95,-180),0.);
    } else if (name=="pool-hollow") {
        v.pos=point(p+right*(choice.half.y+43.)+axis*24.,50.);
        v.target=point(p,0.);
    } else {
        v.pos=point(glm::mix(p,choice.edge({-1.,0.}),.93),1.85);
        v.target=point(p+axis*choice.half.x,-1.);
    }
    return v;
}
}
