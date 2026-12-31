#pragma once

#include "plan.hpp"

namespace town::iberian {

inline bool suitable(const Plan& plan,const Harbour& h) {
    if (h.terminal() || plan.island().desert() || plan.island().jungle()) return false;
    for (double u:{-108.,0.,108.}) for (double v:{-76.,-154.,-240.}) {
        const auto p=h.at(u,v);
        if (plan.island().shore(p)<18. || plan.island().ground(p)>19. ||
            plan.waterReserved(p,32.) || plan.onAirfield(p,110.) || plan.metro().tile(layoutAt(p)) ||
            plan.region(p).hood>=0) return false;
    }
    return true;
}

inline void streets(const Harbour& h,RoadNet& net) {
    const auto street=[&](std::initializer_list<glm::dvec2> points) {
        auto& road=net.roads.emplace_back(RoadKind::Street,6.,2.,-1,false,std::vector<glm::dvec2>(points));
        road.continental=true;
    };
    street({h.gate(),h.at(0,-201),h.at(0,-103),h.at(0,-67)});
    street({h.at(0,-201),h.at(-54,-201),h.at(-54,-103),h.at(0,-103)});
    street({h.at(0,-103),h.at(84,-103),h.at(84,-201),h.at(0,-201)});
}

}
