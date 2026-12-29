#include "fire.hpp"
#include "gen/blast_openings.hpp"

#include <algorithm>
#include <cmath>

namespace fire {

void Building::fragments(fx::Particles& particles,const Breach& hole) const {
    // Use the same chord as the clipped wall, including the second face
    // of a corner and any setback at this height.
    std::vector<gen::blast::Opening> edges;
    for (const auto& level:levels)
        gen::blast::exposures(edges,level.bounds,level.base,level.top,hole);
    bool sound=true;
    for (const auto& edge:edges) {
        const auto& f=edge.frame;
        const float width=edge.hi-edge.lo,h=edge.height;
        const auto normal=glm::vec3(world(f.out)-origin);
        const auto centre=world(f.at((edge.lo+edge.hi)*.5f,h*.5f));
        particles.wallDebris(centre,normal,width,h,origin.y);
        if (view.industrial) continue;
        // A curtain wall may be one long ribbon, with its only sampled
        // centre far outside this bay. Fill missing samples across the cut.
        const int count=std::clamp(int(std::ceil(width/3.6f)),1,5);
        for (int i=0;i<count;++i) {
            const float x=edge.lo+width*(i+.5f)/count;
            auto at=f.at(x,h*.5f);
            float best=.5f*width/count;
            for (const auto& pane:vents) {
                if (!hole.covers(pane.centre) || glm::dot(pane.normal,f.out)<.9f) continue;
                const float along=glm::dot(pane.centre-f.origin,f.right);
                if (std::abs(along-x)>=best) continue;
                best=std::abs(along-x);
                at=pane.centre;
            }
            particles.cladding(world(at),normal,sound,origin.y);
            sound=false;
        }
    }
}

void Building::collapseDust(fx::Particles& particles) const {
    if (levels.empty()) return;
    const auto& box=levels.front().bounds;
    const float strength=view.stage==Stage::Collapsed ? .67f :
                         (view.stage==Stage::Shell ? .91f : 1.21f)+.16f*std::min(view.floors,5);
    for (const auto& [f,width]:footprintWalls(box.min,box.max,.12f)) {
        const auto normal=glm::vec3(world(f.out)-origin);
        const int n=std::clamp(int(std::ceil(width/3.f)),2,9);
        for (int i=0;i<n;++i)
            particles.dust(world(f.at((i+.5f)*width/n,0,.14f)),normal,strength);
    }
}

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
