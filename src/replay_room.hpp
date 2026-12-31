#pragma once

#include "gen/interior.hpp"

#include <memory>

namespace replay {

// The live interior is rebuilt on entry, storey changes and breakage.
// Hold an immutable revision so closing the door in play does not erase
// the earlier room. Consecutive frames normally share the same plan.
struct Room {
    std::shared_ptr<const gen::InteriorPlan> plan;
    int floor=-1;
    float visibility=0.f;

    void capture(const gen::InteriorPlan* live,int detail,float alpha) {
        floor=detail;
        visibility=alpha;
        if (!live) plan.reset();
        else if (!plan || plan->seed!=live->seed || plan->origin!=live->origin ||
                 plan->floors.size()!=live->floors.size() ||
                 plan->broken.size()!=live->broken.size() || plan->breaches.size()!=live->breaches.size())
            plan=std::make_shared<const gen::InteriorPlan>(*live);
    }
};

}
