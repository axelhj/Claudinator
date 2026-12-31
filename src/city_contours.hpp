#pragma once

#include "airfields.hpp"
#include "grid.hpp"
#include "province.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <unordered_map>

namespace terrain {

// Put the relief in place before laying streets or choosing building
// foundations. Fade it inside the survey boundary so a new neighbour
// cannot change the hill under a standing building.
class CityContours {
    using Point=glm::dvec2;
    struct Fold {
        Point at,axis;
        double phase,drift,reach,wave,scale;
        std::vector<Pad> runways;

        double height(Point p,double coast,double base) const {
            const Point offset=p-at;
            const double r=glm::length(offset);
            if (r>=reach) return 0.;
            double strength=scale*(1.-glm::smoothstep(.59*reach,reach,r))*glm::smoothstep(80.,2900.,coast);
            for (const auto& pad:runways) {
                const auto d=p-pad.centre;
                const Point local(glm::dot(d,pad.axis),d.x*pad.axis.y-d.y*pad.axis.x);
                const auto gap=glm::length(glm::max(glm::abs(local)-pad.half,Point(0.)));
                strength*=glm::smoothstep(pad.blend+120.,pad.blend+2900.,gap);
            }
            if (strength<=0.) return 0.;
            const double u=glm::dot(offset,axis),v=offset.x*axis.y-offset.y*axis.x;
            const double broad=std::sin(u/wave+phase+.38*std::sin(v/(wave*1.3)+drift));
            const double spur=std::sin((.35*u+.94*v)/(.38*wave)+drift+.4*broad);
            const double crest=std::sin((u*.87-v*.49)/(.19*wave)-phase-.44*spur);
            // Keep a gentler grade for the market square and its stairs.
            // Shorter folds break up long avenues in the outer districts.
            const double detail=glm::smoothstep(240.,1400.,r);
            const double change=strength*wave*(.032*broad+.0091*spur+.0033*crest*detail);
            if (change>=0.) return change;
            const double depth=std::max(0.,base-3.);
            return change*depth/(depth-change);
        }
    };
    static glm::ivec2 bin(Point p) { return glm::ivec2(glm::floor(p/12288.)); }
    std::vector<Fold> folds_;
    std::unordered_map<std::uint64_t,std::vector<std::size_t>> index_;

public:
    CityContours(std::span<const town::province::Sketch> areas,std::span<const town::Airfield> fields) {
        for (const auto& area:areas) for (const auto& s:area.settlements) {
            if (s.population<12500) continue;
            const auto inner=glm::abs(s.centre-town::province::centre(area.key));
            const double available=town::province::span*.5-std::max(inner.x,inner.y)-1000.;
            const double reach=std::min(available,std::clamp(s.bypass.radius*1.48,4950.,19400.));
            if (reach<3500.) continue;
            Rng random(rng::hash(s.id,0xF04D));
            const double angle=random.uniform(-3.14f,3.14f);
            const double phase=random.uniform(-.97f,.97f);
            const double wave=std::clamp(.142*reach,740.,1810.);
            const auto id=folds_.size();
            Fold fold{s.centre,{std::sin(angle),std::cos(angle)},phase,random.uniform(-3.14f,3.14f),
                      reach,wave,random.uniform(.86f,1.26f),{}};
            for (int field:area.airfields) {
                const auto& f=fields[field];
                if (glm::distance(f.centre,s.centre)>reach+f.length+3900.) continue;
                fold.runways.push_back(f.pad());
                if (f.widebodyAirport()) fold.runways.push_back(f.crossPad());
            }
            const auto lo=bin(s.centre-reach),hi=bin(s.centre+reach);
            for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x)
                index_[grid::pack(x,z)].push_back(id);
            folds_.push_back(std::move(fold));
        }
    }

    double rise(Point p,double coast,double base) const {
        if (index_.empty() || coast<=80.) return 0.;
        const auto key=bin(p);
        const auto it=index_.find(grid::pack(key.x,key.y));
        if (it==index_.end()) return 0.;
        double change=0.;
        for (auto id:it->second) change+=folds_[id].height(p,coast,base);
        return std::max(std::min(0.,3.-base),change);
    }
};

}
