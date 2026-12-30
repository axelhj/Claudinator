#pragma once

#include "fire.hpp"
#include "rng.hpp"

#include <bit>
#include <cmath>

namespace fire {

inline constexpr double kSpotAge=23.,kSpotReach=18.;
enum class Transfer { Crown, Spot, Grass };

inline std::uint64_t rootKey(const Tree& tree) {
    const auto p=tree.trunk.base;
    return rng::hash(grid::key(tree.cell),std::bit_cast<std::uint32_t>(p.x),
                     std::bit_cast<std::uint32_t>(p.y),std::bit_cast<std::uint32_t>(p.z));
}

inline double transferRadius(Transfer pass) {
    return pass==Transfer::Spot ? kSpotReach : pass==Transfer::Grass ? 3. : 24.;
}

// The crown envelope is usually much smaller than the search window.
// Reject gaps before either hashing a tree or asking for water levels.
inline bool inEnvelope(glm::dvec2 source,float crown,const Trunk& t,Transfer pass) {
    const double r=pass==Transfer::Crown ? 2.+std::max(0.f,crown)+std::max(0.f,t.crown) : transferRadius(pass);
    const double x=source.x-t.base.x,z=source.y-t.base.z;
    return x*x+z*z<=r*r+.00001;
}

inline double transferAge(Transfer pass) {
    return pass==Transfer::Spot ? kSpotAge : pass==Transfer::Crown ? 7. : 180.;
}

// The low two bits are the original saved milestones. Dry-season spotting
// gets a separate bit so old burned trees cannot turn into new ignitions.
template<class Spread,class Snag>
void burnTree(Ember& e,double now,bool summer,Spread&& spread,Snag&& snag) {
    const auto age=now-e.start;
    if (age>=7. && (e.next&3u)<1) {
        e.next|=1u;
        spread(Transfer::Crown);
    }
    if (age>=kSpotAge && (e.next&3u)<2 && !(e.next&4u)) {
        e.next|=4u;
        if (summer && e.tree.trunk.crown>0.f) spread(Transfer::Spot);
    }
    if (age>=kSnagAge && (e.next&3u)<2) {
        e.next=(e.next&4u)|2u;
        snag();
    }
    if (age>=180. && (e.next&3u)<3) {
        e.next|=3u;
        if (summer) spread(Transfer::Grass);
    }
}

inline bool transfers(const Tree& a,const Tree& b,Transfer mode,const terrain::Island* ground) {
    const auto root=a.at(),p=b.at();
    const auto v=p-root;
    const auto d2=glm::dot(v,v);
    if (d2<.0001) return false;
    unsigned odds=91;
    if (mode==Transfer::Grass) {
        if (d2>9. || d2<=4.) return false;
        odds=73;
    } else if (mode==Transfer::Spot) {
        if (d2>kSpotReach*kSpotReach || d2<4. || b.trunk.crown<=0.f || a.trunk.crown<=0.f) return false;
        const double flat=std::hypot(v.x,v.z);
        if (flat<.1 || std::abs(v.y)>1.25+.49*flat) return false;
        // Lofted embers can cross a gap between dry crowns. Wind stretches
        // the footprint downwind, while cliffs and open water break the run.
        const double wind=(v.x*.93+v.z*.36)/flat;
        const double reach=std::clamp(7.5+.24*a.trunk.tip()+.61*b.trunk.crown+4.2*wind,6.,kSpotReach);
        if (flat>reach) return false;
        odds=unsigned(std::clamp(74.+19.*wind-19.*std::pow(flat/reach,3.),25.,94.));
        if (ground && flat>5.) {
            const auto q=(p+root)*.5;
            if (ground->shore({q.x,q.z})<0. || ground->inlandWaterLevel({q.x,q.z})) return false;
        }
    } else if (d2>4.) {
        const auto& from=a.trunk;
        const auto& to=b.trunk;
        if (from.crown<=0 || to.crown<=0) return false;
        const double horizontal=std::max(0.,std::hypot(v.x,v.z)-from.crown-to.crown);
        const double vertical=std::max({0.,root.y+.48*from.tip()-p.y-to.tip(),p.y+.48*to.tip()-root.y-from.tip()});
        if (horizontal*horizontal+vertical*vertical>4.) return false;
    }
    const auto chance=rng::hash(grid::key(b.cell),std::llround(p.x*100),std::llround(p.z*100),
                                std::llround(root.x*100),std::llround(root.z*100));
    return (mode==Transfer::Spot ? chance/101 : chance)%100<odds;
}

} // namespace fire
