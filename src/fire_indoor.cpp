#include "fire_panels.hpp"
#include "demolition_mass.hpp"
#include "gen/blast_openings.hpp"

#include <algorithm>
#include <cmath>

namespace fire {

void Building::fragments(fx::Particles& particles,const Breach& hole) const {
    if (hole.roof) {
        // A hit far from every wall still throws pieces of the deck.
        // Settle them on the storey exposed by the blast.
        const auto centre=world({hole.hit.x,hole.top,hole.hit.z});
        const float mass=view.industrial ? .018f : gen::blast::slabDepth*debris::concrete;
        for (const auto dir:{glm::vec3(1,0,0),{-1,0,0},{0,0,1},{0,0,-1}})
            particles.wallDebris(centre,dir,hole.radius,1.35f,origin.y+hole.bottom,mass);
    }
    panelDebris(*this,particles,{&hole,1});
}

void panelDebris(const Building& b,fx::Particles& particles,std::span<const Breach> holes) {
    bool sound=true;
    std::vector<gen::blast::Opening> edges;
    for (const auto& hole:holes) {
        edges.clear();
        for (const auto& level:b.levels)
            gen::blast::exposures(edges,level.bounds,level.base,level.top,hole,b.outline);
        for (const auto& edge:edges) {
            const auto& f=edge.frame;
            const float width=edge.hi-edge.lo,h=edge.height;
            const auto normal=glm::vec3(b.world(f.out)-b.origin);
            const auto centre=b.world(f.at((edge.lo+edge.hi)*.5f,h*.5f));
            if (!hole.glassOnly) particles.wallDebris(centre,normal,width,h,b.origin.y,
                b.view.industrial ? .018f : b.view.floors>1 ? 0.f : debris::facade);
            if (b.view.industrial) continue;
            const int count=std::clamp(int(std::ceil(width/3.6f)),1,5);
            for (int i=0;i<count;++i) {
                const float x=edge.lo+width*(i+.5f)/count;
                auto at=f.at(x,h*.5f);
                float best=.5f*width/count;
                for (const auto& pane:b.vents) {
                    if (!hole.covers(pane.centre) || glm::dot(pane.normal,f.out)<.9f) continue;
                    const float along=glm::dot(pane.centre-f.origin,f.right);
                    if (std::abs(along-x)>=best) continue;
                    best=std::abs(along-x);
                    at=pane.centre;
                }
                particles.cladding(b.world(at),normal,sound,b.origin.y);
                sound=false;
            }
        }
    }
}

void Building::collapseDust(fx::Particles& particles,Stage before) const {
    const float mass=debris::fallen(*this,view.stage)-debris::fallen(*this,before);
    if (mass<=0.f) return;
    const auto lost=[&](Stage stage) {
        if (stage==Stage::Rubble) return view.floors;
        return stage==Stage::Shell ? std::max(0,view.floors-1) : 0;
    };
    const int floors=lost(view.stage)-lost(before);
    const auto& box=levels.front().bounds;
    const float perimeter=gen::parcel::perimeter(box,outline);
    const float strength=std::clamp(.33f+.19f*std::cbrt(mass*3.f),.51f,2.1f);
    for (const auto& [f,width]:gen::parcel::walls(box,outline,.12f)) {
        const auto normal=glm::vec3(world(f.out)-origin);
        const int n=std::clamp(int(std::ceil(width/3.f)),2,9);
        for (int i=0;i<n;++i)
            particles.dust(world(f.at((i+.5f)*width/n,0,.14f)),normal,strength,
                           mass*(width/perimeter)/n,timber,floors);
    }
}

// Firelight behind missing panes is independent of the window material.
// Include the full extent of thermal openings, even beyond the closest
// panes selected for the initial shattering effect.
void exposedRooms(const Building& b,const Structure& damage,std::vector<fx::Source>& out,
                  glm::dvec3 focus,double now) {
    const auto limit=out.size()+(b.slot ? 6 : 16);
    const auto emit=[&](glm::vec3 at,float base,float top) {
        const float pulse=1.f+.13f*std::sin(float(now)*3.2f+at.x*2.f+at.z);
        out.push_back({b.world({at.x,base+.52f,at.z}),{},.46f,pulse,b.origin.y+top-.14});
    };
    if (b.view.steel && !b.levels.empty()) {
        const auto mid=b.levels.front().bounds.centre();
        for (const auto& cut:damage.breaches) {
            if (!cut.glassOnly || cut.bottom!=b.view.bottom || !b.view.covers(cut.hit)) continue;
            const auto inner=glm::mix(cut.hit,glm::vec3(mid.x,cut.hit.y,mid.y),.1f);
            if (glm::distance(b.world(inner),focus)>420.) continue;
            emit(inner,cut.bottom,cut.top);
            if (out.size()>=limit) return;
        }
    }
    for (const auto& pane:b.vents) {
        if (!b.view.covers(pane.centre)) continue;
        if (b.view.steel && std::any_of(damage.breaches.begin(),damage.breaches.end(),
            [&](const auto& c){return c.glassOnly && c.covers(pane.centre);})) continue;
        for (const auto& level:b.levels) {
            if (pane.centre.y<level.base || pane.centre.y>level.top) continue;
            emit(pane.centre-pane.normal*.8f,level.base,level.top);
            break;
        }
        if (out.size()>=limit) return;
    }
}

void Building::indoorSources(std::vector<fx::Source>& out, glm::dvec3 focus, double now) const {
    const auto d=glm::vec3(focus-origin);
    const glm::vec2 eye(front.y*d.x-front.x*d.z,front.x*d.x+front.y*d.z);
    const auto limit=out.size()+(slot ? 5 : 12);
    for (const auto& level:levels) {
        if (d.y<level.base-.35f || d.y>level.top+.15f) continue;
        const auto lo=level.bounds.min+.65f,hi=level.bounds.max-.65f;
        if (glm::any(glm::lessThan(hi,lo)) || glm::distance(eye,glm::clamp(eye,lo,hi))>6.f) continue;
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
                if (!view.covers(at) || (outline.angular() && !gen::parcel::inside(level.bounds,outline,xz,.25f))) continue;
                const float flicker=.86f+.12f*std::sin(float(now)*2.1f+float(seed%100));
                const float age=float(now-start);
                const float reached=age*.32f+.85f;
                const float distance=glm::distance(xz,glm::vec2(view.hit.x,view.hit.z));
                const float spread=glm::smoothstep(0.f,2.f,reached-distance);
                if (spread==0.f) continue;
                const float strength=spread*(.29f+.71f*glm::smoothstep(0.f,60.f,age));
                out.push_back({world(at),{},.73f*strength,flicker*strength,origin.y+level.top-.15});
                if (out.size()>=limit) return;
            }
    }
}

}
