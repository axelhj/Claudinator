#pragma once

#include "plan.hpp"
#include "site_clearance.hpp"

namespace town::strait {

using Point=glm::dvec2;

inline bool clear(Point a,Point b,Point p,Point q,double radius) {
    return !segmentCross(a,b,p,q) && segmentDistance(p,a,b)>radius &&
           segmentDistance(q,a,b)>radius && segmentDistance(a,p,q)>radius &&
           segmentDistance(b,p,q)>radius;
}

// Use existing nodes on both shores. Neither an acute fork nor a road or
// building trapped under the bridge is an acceptable price for the link.
inline bool clearLandings(const Plan& plan,const RoadNet& net,Point a,Point b) {
    const auto along=glm::normalize(b-a);
    const auto lo=glm::min(a,b)-40.,hi=glm::max(a,b)+40.;
    for (const auto& road:net.roads) {
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto p=road.pts[k-1],q=road.pts[k];
            if (glm::any(glm::lessThan(glm::max(p,q),lo)) || glm::any(glm::greaterThan(glm::min(p,q),hi))) continue;
            if (p==a || q==a || p==b || q==b) {
                const auto from=p==a || p==b ? p : q;
                const auto dir=(from==a ? along : -along);
                if (glm::dot((p==from ? q : p)-from,dir)>.72*glm::distance(p,q)) return false;
                continue;
            }
            if (!clear(a,b,p,q,road.halfCorridor()+6.)) return false;
        }
    }
    for (const auto& plot:plan.plots()) {
        if (segmentDistance(plot.centre,a,b)>glm::length(plot.size)*.5+7.) continue;
        const auto ring=plot.boundary();
        for (int i=0;i<ring.count;++i)
            if (!clear(a,b,ring.vertices[i],ring.vertices[(i+1)%ring.count],6.)) return false;
    }
    return true;
}

// One contiguous deep channel with cable towers either side. Require the
// existing sea bridge clearance across the entire water crossing. Both
// abutments must be high dry ground with room to complete the approaches.
inline std::optional<Viaduct> survey(const terrain::Island& land,Point a,Point b) {
    const auto length=glm::distance(a,b);
    if (length<1600. || length>4800.) return {};
    const auto dir=(b-a)/length;
    const auto at=[&](double s) { return a+dir*s; };
    Viaduct v;
    v.river=true; // A cable-stayed span on a local road.
    // The local street follows the ground under each wheel, whereas the
    // bridge starts with a level cross section. Seat the abutment where
    // that transition is smooth across the entire carriageway.
    const auto edge=Point(-dir.y,dir.x)*(kCountryWidth*.5);
    const auto landing=[&](Point start,Point forward) {
        // Keep 24 m of detail blending plus a 12 m junction apron.
        for (double s=36.;s<=64.;s+=4.) {
            const auto p=start+forward*s;
            const double h=roadHeight(land,p);
            const double left=roadHeight(land,p+edge),right=roadHeight(land,p-edge);
            const double crossfall=std::max(std::abs(left-h),std::abs(right-h));
            if (crossfall<.055) return s;
        }
        return 0.;
    };
    v.s0=landing(a,dir);
    v.s1=length-landing(b,-dir);
    if (!v.s0 || v.s1==length) return {};
    v.h0=roadHeight(land,at(v.s0));
    v.h1=roadHeight(land,at(v.s1));
    v.rise=16.;
    v.ramp=300.;
    v.a0=v.s0+v.ramp;
    v.a1=v.s1-v.ramp;
    if (std::min(v.h0,v.h1)<kBridgeClear+kDeckDepth+1.) return {};
    const int n=int(std::ceil(length/4.));
    const auto lateral=Point(-dir.y,dir.x)*5.;
    double first=length,last=0.,deepest=0.,channel=0.;
    double previous=roadHeight(land,a);
    for (int i=0;i<=n;++i) {
        const double s=length*i/n;
        const auto p=at(s);
        const double top=v.top(s,v.over(s) ? 0. : roadHeight(land,p));
        if (std::abs(top-previous)>.108*length/n) return {};
        previous=top;
        const double shore=land.shore(p);
        if (shore<0.) {
            if (s<v.a0-90. || s>v.a1+90. || (last>0. && s-last>6.)) return {};
            first=std::min(first,s);
            last=s;
        }
        if (shore<deepest) deepest=shore,channel=s;
        const auto open=v.over(s) && std::min(s-v.s0,v.s1-s)>.22*v.ramp;
        if (!open && land.reservesWater(p,18.)) return {};
        if (auto w=land.watershed().sample(p);w && w->signedBankDistance<18. &&
            top<w->surface+kDeckDepth+10.) return {};
        for (auto q:{p,p+lateral,p-lateral})
            if (land.ground(q)+(open ? kDeckDepth : 0.)>top) return {};
    }
    const double half=kMainSpan*.5;
    const double left=std::max(v.a0,first)+half+24.,right=std::min(v.a1,last)-half-24.;
    if (left>right || deepest>-160.) return {};
    const double centre=std::clamp(channel,left,right);
    v.pylons={centre-half,centre+half};
    return v;
}

inline bool connect(const Plan& plan,RoadNet& net,Point a,Point b) {
    auto span=survey(plan.island(),a,b);
    if (!span || !clearLandings(plan,net,a,b)) return false;
    const SiteClearance sites(plan.airfields(),plan.harbours(),240.);
    const auto dir=glm::normalize(b-a);
    Road road{RoadKind::Arterial,kCountryWidth,0.,-1,false,{a},0,-1};
    for (double s:{span->s0,span->a0,span->a1,span->s1,glm::distance(a,b)}) {
        const auto from=road.pts.back();
        const auto to=s>span->s1 ? b : a+dir*s;
        const int n=int(std::ceil(glm::distance(from,to)/12.));
        for (int i=1;i<=n;++i) {
            const auto p=i==n ? to : glm::mix(from,to,double(i)/n);
            if (sites.blocked(p,180.,240.) || plan.nearRail(p,50.)) return false;
            road.pts.push_back(p);
        }
    }
    span->road=net.roads.size();
    net.roads.push_back(std::move(road));
    net.viaducts.push_back(std::move(*span));
    return true;
}

}
