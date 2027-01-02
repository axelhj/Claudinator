#pragma once

#include "province_survey.hpp"
#include "terrain_outer.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <vector>

namespace town {

class MapArchipelagos {
    using Point=glm::dvec2;
public:
    struct Group {
        Point lo{1.e18},hi{-1.e18};
        int islands=0;
        void add(Point p,double radius) {
            lo=glm::min(lo,p-radius);
            hi=glm::max(hi,p+radius);
            ++islands;
        }
        Point centre() const { return (lo+hi)*.5; }
        double scale(Point screen) const {
            const auto pitch=(hi-lo)/screen;
            return std::max(.4,1.3*std::max(pitch.x,pitch.y));
        }
    };

    MapArchipelagos()=default;
    MapArchipelagos(const terrain::Island& land,const RegionFrame& frame) {
        std::map<int,Group> local;
        for (const auto& islet:land.islets().all())
            local[islet.chain].add(islet.centre,islet.radius());
        for (const auto& entry:local) if (entry.second.islands>=2) groups_.push_back(entry.second);
        if (!frame.streaming) return;
        // The player can start inland. Survey the current chart first, then
        // the others in atlas order, without generating a province or roads.
        ocean(land,{});
        for (const auto& region:planet(frame.worldSeed)) if (region.id!=frame.id)
            ocean(province::terrainBase(region),region.origin-frame.origin);
    }

    bool empty() const { return groups_.empty(); }
    const Group* cycle() {
        return empty() ? nullptr : &groups_[next_++%groups_.size()];
    }

private:
    std::vector<Group> groups_;
    std::size_t next_=0;

    // Shelves can swallow a chain and the chart rim can cut it off. A
    // generated centre alone is insufficient. Look for an offshore ring
    // of sea and use its radius to leave the shore in view at any aspect.
    static double offshore(const terrain::Island& land,Point p) {
        if (land.shore(p)<1000.) return 0.;
        for (double radius:{100000.,150000.,200000.,250000.,300000.}) {
            bool sea=true;
            for (int i=0;i<16;++i) {
                const double a=i*std::numbers::pi/8.;
                if (land.shore(p+radius*Point(std::cos(a),std::sin(a)))>-1000.) {
                    sea=false;
                    break;
                }
            }
            if (sea) return radius;
        }
        return 0.;
    }

    void ocean(const terrain::Island& land,Point offset) {
        using namespace terrain::outer;
        for (int chain:{0,1}) {
            Group group;
            Point previous{};
            bool channel=false;
            for (int k=0;k<=10;++k) {
                const auto p=RegionalPlate::chart(land.seed(),chainCentre(land.seed(),chain,k),-land.beachDir());
                const double radius=offshore(land,p);
                if (!radius) continue;
                if (group.islands && land.shore(.5*(previous+p))<-1000.) channel=true;
                previous=p;
                group.add(p+offset,radius);
            }
            if (channel) groups_.push_back(group);
        }
    }
};

}
