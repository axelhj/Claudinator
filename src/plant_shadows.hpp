#pragma once

#include "gen/car.hpp"
#include <algorithm>
#include <span>

namespace tree_batch {

// Test every original group against the sun's frustum. Consecutive
// visible groups in the same instance buffer can share one shadow draw.
// Every parked group still needs its own list of removed vehicle slots.
template<class Visible,class Emit>
void shadows(std::span<const gen::InstanceGroup> groups,glm::vec3 eye,int lod,
             const Visible& visible,const Emit& emit) {
    gen::InstanceGroup run{};
    int detail=0;
    bool shared=false;
    const auto flush=[&] {
        if (!run.count) return;
        emit(run,detail,!shared);
        shared=true;
        run.count=0;
    };
    for (const auto& g:groups) {
        if (!gen::castsShadow(g.model)) continue;
        const bool shrub=gen::shrub(g.model),small=gen::smallProp(g.model) || shrub;
        const float distance=small ? glm::distance(eye,glm::clamp(eye,g.lo,g.hi)) : 0.f;
        if (small && distance>(shrub ? 210.f : 125.f)) continue;
        const int ordinary=small ? std::min(lod,1) : lod;
        const int level=gen::hasImpostor(g.model) || (small && distance>64.f) ? 1 : ordinary;
        if (!visible(g,level)) continue;
        if (gen::isCar(g.model)) {
            flush();
            emit(g,level,true);
            shared=false;
        } else if (run.count && run.model==g.model && level==detail && run.first+run.count==g.first) {
            run.count+=g.count;
            run.lo=glm::min(run.lo,g.lo);
            run.hi=glm::max(run.hi,g.hi);
            run.maxScale=std::max(run.maxScale,g.maxScale);
        } else {
            flush();
            run=g;
            detail=level;
        }
    }
    flush();
}

} // namespace tree_batch
