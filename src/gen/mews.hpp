#pragma once

#include "gen/mews_path.hpp"

#include <span>
#include <vector>

namespace gen::mews {

template<class Draw>
void each(std::span<const Placement> sites,Draw draw) {
    for (std::size_t i=0;i<sites.size();++i) {
        const auto& a=sites[i];
        if (a.mewsStep<=0 || !a.mewsSide) continue;
        const auto j=i+std::size_t(a.mewsStep);
        if (j>=sites.size()) continue;
        const auto& b=sites[j];
        if (b.mewsSide==a.mewsSide && b.mewsStep==-a.mewsStep)
            draw(a,b,path(a,b,a.mewsSide));
    }
}

// Shared by the street-furniture and ground-cover passes, which also
// receive neighbouring lots. No compound alley can cross the cell edge.
inline std::vector<Path> paths(std::span<const Placement> sites) {
    std::vector<Path> out;
    each(sites,[&](const Placement&,const Placement&,const Path& route) {
        const auto v=route.line.front();
        if (std::min(v.x,v.y)>=0.f && std::max(v.x,v.y)<grid::kCellSize) out.push_back(route);
    });
    return out;
}

} // namespace gen::mews
