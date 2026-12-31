#pragma once

#include "gen/placement.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>

namespace gen::garden {

// Reserve a shallow planted court within the existing front setback.
// The building and all its original entrance and vehicle paths stay put.
inline bool eligible(const Placement& p) {
    if (!p.apartments && p.type!=BuildingType::Office && p.type!=BuildingType::Loft &&
        p.type!=BuildingType::HighRise) return false;
    return p.facility==Facility::None && !p.fuel && !p.services && !p.dealership() &&
           !p.cornerShop && !p.outline.angular() && p.stone==StoneHouse::None &&
           !p.rowFloors && p.walk.width>0.f && !p.walk.truck &&
           p.walk.front==p.forward && p.walk.gate.y-p.footprint.max.y>=1.97f &&
           p.footprint.size().x>=6.52f;
}

struct Bed {
    float left,right;
    float length() const { return right-left; }
};

struct Court {
    std::array<Bed,4> beds{};
    int count=0;
    float left=0,right=0,z=0;
    std::uint64_t seed=0;
    explicit operator bool() const { return count>0; }
    template<class Visit> void each(Visit visit) const {
        for (int i=0;i<count;++i) visit(beds[i]);
    }

    FrontWalk paving(const Placement& p) const {
        auto w=p.walk;
        w.start={.5f*(left+right),p.footprint.max.y-.047f};
        w.gate.x=w.start.x;
        w.width=w.mouth=.5f*(right-left);
        return w;
    }
};

inline Court plan(const Placement& p) {
    if (!eligible(p)) return {};
    Court court;
    court.seed=rng::hash(p.seed,0xF01759);
    if (court.seed%2) return {};
    const auto& w=p.walk;
    const auto& drive=p.drive;
    court.left=p.footprint.min.x+.082f;
    court.right=p.footprint.max.x-.082f;
    if (drive.width>0.f) {
        const auto min=std::min(drive.start.x-drive.width,drive.gate.x-drive.mouth)-.27f;
        const auto max=std::max(drive.start.x+drive.width,drive.gate.x+drive.mouth)+.27f;
        if (min>w.gate.x) court.right=std::min(court.right,min);
        else if (max<w.gate.x) court.left=std::max(court.left,max);
        else return {};
    }
    const float face=p.footprint.max.y;
    court.z=face+std::clamp(.51f*(w.gate.y-face),.88f,3.8f);
    const auto place=[&](float a,float b) {
        if (b-a<1.24f) return;
        // Hold the beds toward the outside of an entrance. Large shop
        // windows still have space for people to stop in front of them.
        const float span=std::min(b-a,5.3f);
        const float x=a+.35f*(b-a-span);
        court.beds[court.count++]={x,x+span};
    };
    float start=court.left+.39f;
    const float end=court.right-.39f;
    const auto gap=[&](float a,float b) {
        place(start,std::min(a,end));
        start=std::max(start,b);
    };
    if (p.street==StreetLevel::Housing) {
        gap(std::min(w.start.x-w.width,w.gate.x-w.mouth)-.51f,
            std::max(w.start.x+w.width,w.gate.x+w.mouth)+.51f);
    } else {
        // A mixed-use wing has two extra potential doors. Reserve the
        // entire door bay, including the offset pane of a shopfront.
        const auto facade=p.model().office.facade;
        const float corner=facade.corner;
        const auto bays=repeatAlong(p.footprint.size().x-2.f*corner,facade.bay);
        for (int i=0;i<bays.count;++i) {
            if (i!=bays.count/2 && !shopDoor(p.street,i,bays.count)) continue;
            const float x=p.footprint.min.x+corner+bays.centre(i);
            gap(x-bays.step*.5f-.25f,x+bays.step*.5f+.25f);
        }
    }
    place(start,end);
    return court;
}

} // namespace gen::garden
