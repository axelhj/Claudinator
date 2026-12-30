#pragma once

#include "layout.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <numbers>

namespace town::blocks {

inline constexpr int kSide=4;
inline constexpr double kPitch=kLayoutSize/kSide;

struct Group {
    unsigned slots=0;
    bool historic=false,borough=false;
    glm::dvec2 centre{};
    double angle=0.;
    std::uint64_t seed=0;
    bool largeQuarter() const { return historic && std::popcount(slots)==4; }
};

inline unsigned adjacent(unsigned slots) {
    return (((slots & 0x7777u)<<1) | ((slots & 0xEEEEu)>>1) | (slots<<4) | (slots>>4)) & 0xFFFFu;
}

template<class Visit>
void eachSlot(unsigned slots,Visit visit) {
    for (;slots;slots&=slots-1) visit(std::countr_zero(slots));
}

// Neighbourhoods retain their own addresses, parks and local land use.
// Give connected sets of them one street survey and a common building line.
struct Groups {
    std::array<int,kSide*kSide> owners{};
    std::vector<Group> groups;
    glm::dvec2 origin;
    unsigned reserved=0;

    Groups(glm::ivec2 cell,std::vector<Neighbourhood>& hoods,District use,bool centre,std::uint64_t salt)
        : origin(glm::dvec2(cell)*kLayoutSize) {
        unsigned available=0,old=0;
        for (int i=1;i<int(hoods.size());++i) {
            const auto& h=hoods[i];
            const auto slot=glm::ivec2(glm::floor((h.centre-origin)/kPitch));
            const int j=slot.x+kSide*slot.y;
            owners[j]=i;
            if (h.site==PublicSite::Arena || h.site==PublicSite::Mall) continue;
            available|=1u<<j;
            if (h.oldTown) old|=1u<<j;
        }
        Rng r(rng::hash(salt,0xC17A));
        int needed=(3*int(hoods.size()-1)+int(r.below(5)))/5;
        auto take=[&](unsigned mask,bool historic,bool borough=false) {
            Group g;
            g.slots=mask;
            g.historic=historic;
            g.borough=borough;
            g.seed=rng::hash(salt,0xD157,mask);
            Rng grid(g.seed);
            g.angle=g.largeQuarter() ? grid.uniform(-.08f,.08f) : grid.uniform(-.72f,.72f);
            if (borough) {
                const bool tall=std::popcount((mask>>std::countr_zero(mask))&15u)==2;
                g.angle=(tall ? .5*std::numbers::pi : 0.)+grid.uniform(-.041f,.041f);
            }
            eachSlot(mask,[&](int i) {
                auto& h=hoods[owners[i]];
                h.borough=borough;
                h.districtGroup=std::uint8_t(groups.size()+1);
                h.angle=g.angle;
                h.reach=std::max(h.reach,.87*kPitch);
                h.density=std::max(h.density,use==District::Upscale ? .76f : 1.07f);
                if (use==District::Commercial) h.centreReach=kPitch*.39;
                if (historic) {
                    h.oldTown=true;
                    h.avenue=false;
                    h.density=1.15f;
                }
                g.centre+=origin+kPitch*glm::dvec2(i%kSide+.5,i/kSide+.5);
            });
            g.centre/=std::popcount(mask);
            groups.push_back(g);
            reserved|=mask;
            needed-=std::popcount(mask);
            available&=~mask;
            old&=~mask;
        };

        // A whole kilometre-wide historic centre is exceptional. Expand
        // around an existing old street without displacing civic sites.
        if (centre && use==District::Downtown && old && r.below(6)==0) {
            int best=0;
            unsigned chosen=0;
            for (int z=0;z<3;++z) for (int x=0;x<3;++x) {
                const unsigned mask=0x33u<<(z*kSide+x);
                if ((mask&available)!=mask || !(mask&old)) continue;
                int score=10*std::popcount(mask&old)+int(r.below(7));
                eachSlot(mask,[&](int i) {
                    if (hoods[owners[i]].site!=PublicSite::None && !(old&(1u<<i))) score-=30;
                });
                if (score>best) best=score,chosen=mask;
            }
            if (chosen) take(chosen,true);
        }
        // A cluster of pre-existing lanes gets the same crossing rules,
        // keeping a smaller old quarter joined even in less central tiles.
        while (old) {
            unsigned mask=1u<<std::countr_zero(old);
            while (const unsigned next=adjacent(mask)&old&~mask) mask|=next;
            old&=~mask;
            available&=~mask;
            if (std::popcount(mask)==4 && (0x33u<<std::countr_zero(mask))==mask) {
                // In the south an existing four-neighbourhood old town
                // usually has two markets on slightly different bearings.
                // Keep the 15 by 15 survey for the exceptional case above.
                const auto pair=(r.below(2) ? 0x11u : 0x3u)<<std::countr_zero(mask);
                take(pair,true);
                take(mask&~pair,true);
            } else if (std::popcount(mask)>=2) take(mask,true);
        }
        // Reserve a long run of ordinary blocks for broader lots before
        // filling the remaining allocation. Parks and missing slots break
        // the run. The historic centre has first choice of its footprint.
        Rng districts(rng::hash(salt,0xB070));
        if (needed>=6 && districts.chance(.27f)) {
            unsigned mask=0,count=0;
            for (int length:{4,3}) {
                if (needed<2*length) continue;
                for (int w:{length,2}) {
                    const int h=w==2 ? length : 2;
                    for (int z=0;z+h<=kSide;++z) for (int x=0;x+w<=kSide;++x) {
                        unsigned rectangle=0;
                        for (int j=0;j<h;++j) rectangle|=((1u<<w)-1)<<(kSide*(z+j)+x);
                        if ((available&rectangle)==rectangle && districts.below(++count)==0) mask=rectangle;
                    }
                }
                if (mask) break;
            }
            if (mask) take(mask,false,true);
        }
        // Grow towards neighbouring districts. Prefer compact shapes over
        // ribbons, but let parks, rail and the urban fringe interrupt them.
        while (needed>=2 && (available&adjacent(available))) {
            const int size=std::min(needed,5+int(r.below(5)));
            unsigned chosen=0;
            for (int k=0;k<size;++k) {
                unsigned candidates=available&~chosen&adjacent(chosen ? chosen : available);
                if (!candidates) break;
                int best=-1;
                unsigned next=0;
                eachSlot(candidates,[&](int i) {
                    const unsigned near=adjacent(1u<<i);
                    const int score=21*std::popcount(near&chosen)+4*std::popcount(near&available)+int(r.below(15));
                    if (score>best) next=1u<<i,best=score;
                });
                chosen|=next;
            }
            if (std::popcount(chosen)<2) break;
            take(chosen,false);
        }
    }
};

} // namespace town::blocks
