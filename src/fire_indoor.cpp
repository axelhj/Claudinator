#include "fire.hpp"

#include <algorithm>
#include <cmath>

namespace fire {

void Building::indoorSources(std::vector<fx::Source>& out, glm::dvec3 focus, double now) const {
    const auto d=glm::vec3(focus-origin);
    const glm::vec2 eye(front.y*d.x-front.x*d.z,front.x*d.x+front.y*d.z);
    const auto limit=std::min<std::size_t>(14,out.size()+(slot ? 5 : 12));
    for (const auto& level:levels) {
        if (d.y<level.base-.35f || d.y>level.top+.15f) continue;
        const auto lo=level.bounds.min+.65f,hi=level.bounds.max-.65f;
        if (glm::any(glm::lessThan(hi,lo)) || glm::distance(eye,glm::clamp(eye,lo,hi))>6.f) continue;
        // A fixed grid keeps individual fires stationary as the viewer moves.
        // Visit the nearest cells first in a large hall.
        const auto size=glm::max(glm::ivec2(1),glm::ivec2(glm::ceil((hi-lo)/2.45f)));
        const auto step=(hi-lo+.5f)/glm::vec2(size);
        const auto centre=glm::clamp(glm::ivec2(glm::floor((eye-lo+.25f)/step)),glm::ivec2(0),size-1);
        for (int ring=0;ring<=4 && out.size()<limit;++ring)
            for (int j=-ring;j<=ring;++j) for (int i=-ring;i<=ring;++i) {
                if (std::max(std::abs(i),std::abs(j))!=ring) continue;
                const auto k=centre+glm::ivec2(i,j);
                if (k.x<0 || k.y<0 || k.x>=size.x || k.y>=size.y) continue;
                const auto seed=rng::hash(view.seed,k.x,k.y,int(level.base*10));
                const auto xz=lo-.25f+(glm::vec2(k)+.5f)*step;
                const glm::vec3 at(xz.x,level.base+.45f,xz.y);
                if (!view.covers(at)) continue;
                const float flicker=.86f+.12f*std::sin(float(now)*2.1f+float(seed%100));
                const float strength=view.stage==Stage::Vented ? 1.f : .68f;
                out.push_back({world(at),{},.73f*strength,flicker*strength,origin.y+level.top-.15});
                if (out.size()>=limit) return;
            }
    }
}

}
