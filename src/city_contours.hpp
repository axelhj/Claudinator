#pragma once

#include "airfields.hpp"
#include "continental_plains.hpp"
#include "grid.hpp"
#include "province.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <unordered_map>

namespace terrain {

// Put the relief in place before laying streets or choosing building
// foundations. Fade it inside the survey boundary so a new neighbour
// cannot change the hill under a standing building.
class CityContours {
    using Point=glm::dvec2;
    struct Hill {
        Point summit,inverseWidth;
        double height,lean;
        bool pointed=false;

        double rise(Point p) const {
            const Point d=(p-summit)*inverseWidth;
            const double r2=glm::dot(d,d);
            if (r2>=1.) return 0.;
            // Rounded street crests and steep-sided spurs share a flat foot.
            const double k=pointed ? 1.-std::sqrt(r2) : 1.-r2;
            return height*k*k*(1.+d.x*lean);
        }
    };
    struct Hills {
        double pitch=0.;
        int radius=0;
        std::vector<Hill> peaks;

        void populate(Rng& random,double reach,bool gentle) {
            pitch=std::min(.47*reach,double(random.uniform(2400.f,3650.f)));
            if (!gentle && random.chance(.38f))
                pitch=random.chance(.22f) ? random.uniform(365.f,650.f) : random.uniform(950.f,2100.f);
            radius=int(std::ceil(reach/pitch));
            const double amplitude=random.uniform(.81f,1.12f);
            const float prominence=random.uniform(.055f,.17f);
            for (int z=-radius;z<=radius;++z) for (int x=-radius;x<=radius;++x) {
                const Point summit=Point(x,z)+Point{random.uniform(-.17f,.17f),random.uniform(-.17f,.17f)};
                const double distance=glm::length(summit)*pitch;
                const bool tall=!gentle && distance>5100. && random.chance(prominence);
                const float narrow=tall ? .69f : .52f;
                const Point width{random.uniform(narrow,.82f),random.uniform(narrow,.82f)};
                // Broader hills can rise higher without making streets impassable.
                // Keep the square clear and the first ring of hills gentler.
                const double grade=tall ? random.uniform(.052f,.071f) : random.uniform(.016f,.034f);
                const double rise=std::min(width.x,width.y)*pitch*grade*amplitude;
                const double height=x==0 && z==0 ? 0. : distance<4500. ? rise*.66 : rise;
                peaks.push_back({summit,1./width,height,random.uniform(-.48f,.48f),random.chance(.15f)});
            }
        }

        double height(Point local) const {
            // Jitter plus support is less than one cell, so only four peaks
            // can contribute. Both height and slope vanish at their edges.
            const Point p=local/pitch;
            const auto corner=glm::ivec2(glm::floor(p))+radius;
            const int stride=2*radius+1;
            double sum=0.;
            for (int z=0;z<=1;++z) for (int x=0;x<=1;++x) {
                const auto& hill=peaks[(corner.y+z)*stride+corner.x+x];
                sum+=hill.rise(p);
            }
            return sum;
        }
    };
    struct Fold {
        Point at,axis;
        double phase,drift,reach,wave,scale;
        std::vector<Pad> runways;
        Hills hills{};
        std::array<Hill,2> spurs{};
        std::vector<Hill> headlands{};

        // An arc of wooded hills behind small coastal markets. The
        // centre, seafront and beach stay low enough for a street grid.
        void headlandHills(std::uint64_t id,const Island& land) {
            if (land.shore(at)>1800.) return;
            const auto slope=[&](Point v){return land.shore(at+v)-land.shore(at-v);};
            const Point normal{slope({130.,0.}),slope({0.,130.})};
            if (glm::length(normal)<1.) return;
            Rng r(rng::hash(id,0xC04D));
            const double angle=std::atan2(normal.y,normal.x);
            for (int i=-4;i<=4;++i) {
                const double a=angle+i*.427+r.uniform(-.135f,.135f);
                const double range=r.uniform(1030.f,1840.f);
                const Point p=Point(std::cos(a),std::sin(a))*range;
                if (land.shore(at+p)<420.) continue;
                const double radius=std::min(range-540.,double(r.uniform(440.f,870.f)));
                const double height=radius*r.uniform(.145f,.39f);
                headlands.push_back({p,1./(Point(1.,r.uniform(.74f,1.f))*radius),
                    height,r.uniform(-.42f,.42f),r.chance(.18f)});
            }
        }

        void summits(std::uint64_t id,double radius) {
            if (radius<=0.) return;
            Rng random(rng::hash(id,0xF04E));
            const int count=random.range(1,2);
            for (int i=0;i<count;++i) {
                const double angle=random.uniform(-1.25f,1.25f)+i*3.14159265;
                const double site=radius*random.uniform(.32f,.74f);
                const double width=std::min(.78*site,random.uniform(.17f,.31f)*radius);
                const Point axes=Point(1.,random.uniform(1.f,1.46f))*width;
                spurs[i]={Point(std::cos(angle),std::sin(angle))*site,1./axes,
                          width*random.uniform(.020f,.038f),random.uniform(-.23f,.23f),random.chance(.3f)};
            }
        }

        double height(Point p,double coast,double base) const {
            const Point offset=p-at;
            const double r=glm::length(offset);
            if (r>=reach) return 0.;
            double strength=scale*(1.-glm::smoothstep(.59*reach,reach,r));
            for (const auto& pad:runways) {
                const auto d=p-pad.centre;
                const Point local(glm::dot(d,pad.axis),d.x*pad.axis.y-d.y*pad.axis.x);
                const auto gap=glm::length(glm::max(glm::abs(local)-pad.half,Point(0.)));
                strength*=glm::smoothstep(pad.blend+120.,pad.blend+2900.,gap);
            }
            if (strength<=0.) return 0.;
            double headland=0.;
            for (const auto& hill:headlands) headland=std::max(headland,hill.rise(offset));
            headland*=strength*glm::smoothstep(165.,610.,coast);
            strength*=glm::smoothstep(80.,2900.,coast);
            const double u=glm::dot(offset,axis),v=offset.x*axis.y-offset.y*axis.x;
            const double broad=std::sin(u/wave+phase+.64*std::sin(v/(wave*1.3)+drift));
            const double spur=std::sin((.35*u+.94*v)/(.38*wave)+drift+.4*broad);
            const double crest=std::sin((u*.87-v*.49)/(.19*wave)-phase-.44*spur);
            // Keep a gentler grade for the market square and its stairs.
            // Shorter folds break up long avenues in the outer districts.
            const double detail=glm::smoothstep(240.,1400.,r);
            double change=strength*wave*(.024*broad+.0088*spur+.0036*crest*detail);
            if (!hills.peaks.empty()) change+=strength*hills.height({u,v});
            for (const auto& hill:spurs) change+=strength*hill.rise({u,v});
            change+=headland;
            if (change>=0.) return change;
            const double depth=std::max(0.,base-3.);
            return change*depth/(depth-change);
        }
    };
    static glm::ivec2 bin(Point p) { return glm::ivec2(glm::floor(p/12288.)); }
    using Plain=town::province::Plains::Plain;
    struct Lowland {
        Plain area;
        std::uint64_t seed;
        std::vector<Pad> pads;

        double blend(Point p,double level) const {
            auto t=area.weight(p);
            if (t<=0.) return level;
            for (const auto& pad:pads) {
                const auto d=p-pad.centre;
                const Point local(glm::dot(d,pad.axis),d.x*pad.axis.y-d.y*pad.axis.x);
                const auto gap=glm::length(glm::max(glm::abs(local)-pad.half,Point(0.)));
                t*=glm::smoothstep(pad.blend+120.,pad.blend+5500.,gap);
            }
            const double plain=area.height+5.*noise::gradient(seed,p/5500.)+1.25*noise::gradient(seed+1,p/1300.);
            return glm::mix(level,plain,t);
        }
    };
    std::vector<Lowland> plains_;
    std::vector<Fold> folds_;
    std::unordered_map<std::uint64_t,std::vector<std::size_t>> index_;

public:
    CityContours(std::span<const town::province::Sketch> areas,std::span<const town::Airfield> fields,
                 const town::province::Plains* plains=nullptr,const Island* land=nullptr) {
        if (plains) for (const auto& site:plains->all()) for (const auto& area:areas) {
            if (site.key!=area.key) continue;
            Lowland basin{site,area.id,{}};
            for (int field:area.airfields) {
                const auto& f=fields[field];
                basin.pads.push_back(f.pad());
                if (f.widebodyAirport()) basin.pads.push_back(f.crossPad());
            }
            plains_.push_back(std::move(basin));
        }
        for (const auto& area:areas) for (const auto& s:area.settlements) {
            if (s.population<3100) continue;
            const auto inner=glm::abs(s.centre-town::province::centre(area.key));
            const double available=town::province::span*.5-std::max(inner.x,inner.y)-1000.;
            // The underlying folds predate the extent of the built districts.
            const double radius=s.bypass.radius/s.urbanScale();
            const double reach=std::min(available,std::clamp(radius*1.48,4950.,19400.));
            if (reach<3500.) continue;
            Rng random(rng::hash(s.id,0xF04D));
            const double angle=random.uniform(-3.14f,3.14f);
            const double phase=random.uniform(-3.14f,3.14f);
            const double wave=std::clamp(.142*reach,740.,1810.);
            const auto id=folds_.size();
            Fold fold{s.centre,{std::sin(angle),std::cos(angle)},phase,random.uniform(-3.14f,3.14f),
                      reach,wave,random.uniform(.78f,1.24f),{}};
            if (land && !land->desert() && s.population<100000) fold.headlandHills(s.id,*land);
            fold.summits(s.id,std::min(s.bypass.radius,.68*reach));
            // One third retain the original folds. The other two thirds
            // add local hills, including three in sixty cities with gentler
            // rolling terrain and no tall summits.
            const auto kind=rng::hash(s.id,0xAA19)%60;
            if (s.population>=60000 && kind%3!=0) {
                const bool gentle=kind<5; // 1, 2 or 4.
                fold.scale*=gentle ? random.uniform(.31f,.45f) : random.uniform(1.05f,1.14f);
                fold.hills.populate(random,reach,gentle);
            }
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
        if (coast<=80. || (index_.empty() && plains_.empty())) return 0.;
        const auto key=bin(p);
        const auto it=index_.find(grid::pack(key.x,key.y));
        double change=0.;
        if (it!=index_.end()) for (auto id:it->second) change+=folds_[id].height(p,coast,base);
        for (const auto& basin:plains_) change=basin.blend(p,base+change)-base;
        return std::max(std::min(0.,3.-base),change);
    }
};

}
