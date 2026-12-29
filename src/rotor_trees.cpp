#include "aircraft.hpp"
#include "fire.hpp"

namespace phys {
namespace {
// Distance from a point to the circular rotor disc, in the tilted rotor
// frame. A spherical cap on either end of the crown keeps its tip narrow.
float distanceToDisc(glm::vec3 d,glm::vec3 normal) {
    const float h=glm::dot(d,normal);
    const float over=std::max(0.f,glm::length(d-h*normal)-gen::kRotorRadius);
    return std::sqrt(h*h+over*over);
}

// Closest approach of a vertical segment to the rotor disc. The distance
// to this convex set is convex along the segment, including in a bank.
float treeDistance(glm::vec3 root,glm::vec3 normal,float low,float high) {
    const auto dist=[&](float h){return distanceToDisc(root+glm::vec3(0,h,0),normal);};
    if (std::abs(normal.y)>.99999f) return dist(std::clamp(-root.y,low,high));
    for (int i=0;i<15;++i) {
        const float a=std::lerp(low,high,1.f/3.f), b=std::lerp(low,high,2.f/3.f);
        if (dist(a)<dist(b)) high=b;
        else low=a;
    }
    return dist((low+high)*.5f);
}
}

void Aircraft::rotorTrees(const fire::Scene& trees) {
    const auto hub=worldPoint(spec_.prop);
    const auto start=prev_.pos+glm::dvec3(prev_.rot*spec_.prop);
    const auto delta=glm::vec3(hub-start);
    const auto axis=cur_.rot*glm::vec3(0,1,0), previous=prev_.rot*glm::vec3(0,1,0);
    const float travel=glm::length(delta)+gen::kRotorRadius*glm::distance(previous,axis);
    // Sweep the disc at sub-trunk intervals, even when crossing a cell edge.
    const int steps=std::clamp(int(std::ceil(travel/.18f)),1,64);
    const double extent=gen::kRotorRadius+16.+travel;
    const auto lo=grid::cellAt(hub.x-extent,hub.z-extent), hi=grid::cellAt(hub.x+extent,hub.z+extent);
    float drag=0;
    for (int x=lo.x;x<=hi.x;++x) for (int z=lo.z;z<=hi.z;++z) {
        const grid::CellCoord cell{x,z};
        const auto* grove=trees.grove(cell);
        if (!grove) continue;
        const auto o=grid::cellOrigin(cell);
        const auto local=glm::vec3(start-glm::dvec3(o.x,0,o.y));
        const auto* damage=trees.changes(cell);
        for (const auto& t:*grove) {
            const auto root=t.base-local;
            const float broad=gen::kRotorRadius+travel;
            const float reach=broad+std::max(t.radius,t.crown);
            if (root.x*root.x+root.z*root.z>reach*reach || root.y>broad || root.y+t.tip()<-broad) continue;
            if (damage && (damage->missing(t.base) || damage->cut(t.base,1.45f))) continue;
            const bool bare=damage && std::any_of(damage->trees.begin(),damage->trees.end(),
                [&](const auto& burnt){return burnt.base==t.base;});
            const float top=bare ? t.height : t.tip();
            const float radius=std::min(t.crown,.5f*(top-.8f*t.height));
            for (int i=0;i<=steps;++i) {
                const float f=float(i)/float(steps);
                const auto n=glm::normalize(glm::mix(previous,axis,f));
                const auto d=root-f*delta;
                if (treeDistance(d,n,0,top)<=t.radius+.025f) {
                    // A solid strike stops the blades. A stationary rotor
                    // blocked while starting cannot spool up through a trunk.
                    if (throttle_>.15f) crashed_=true;
                    throttle_=0.f;
                    hold_.active=false;
                    return;
                }
                if (bare || radius<=0.f) continue;
                const float depth=radius-treeDistance(d,n,.8f*t.height+radius,top-radius);
                if (depth>0.f) drag=std::max(drag,glm::smoothstep(0.f,radius,depth)+.15f);
            }
        }
    }
    if (drag>0.f) {
        // throttle_ is shaft speed for helicopters. Lift already follows
        // its square, and the normal governor recovers after leaving the tree.
        throttle_*=std::exp(-(.54f+1.05f*drag)*World::kStep);
        if (throttle_<.88f) hold_.active=false;
    }
}
}
