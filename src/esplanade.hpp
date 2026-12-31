#pragma once

#include "roads.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace town::esplanade {

using Point=glm::dvec2;

// One 4.2 m traffic lane in each direction. Either put the two 6.35 m
// rows between the travel lanes, or reflect them out to the sidewalks.
inline constexpr double width=26., walk=1.5, hedge=2.45, verge=8.8;
inline constexpr double lane=(width*.5+verge)*.5,roadway=width*.5-verge;
inline constexpr double curbEntry=hedge+roadway,curbLane=hedge+roadway*.5;
inline constexpr double benchEdge=4.2, benchHalf=1.58, parallelEdge=5.52;
inline constexpr double setback=16.;
inline bool divided(const Road& r) {
    return r.kind==RoadKind::Collector && r.sidewalk>=2.5 && r.width>=width &&
           !r.grade && !r.dirt && !r.slip;
}

// A neighbourhood keeps the same profile through its whole avenue,
// including stretches which get split while clearing side streets.
inline bool curbside(const Road& r) {
    return r.hood>0 && rng::hash(0xC0B,r.hood)%5<2;
}
inline double travel(const Road& r) { return curbside(r) ? curbLane : lane; }
inline constexpr double curbParallel=curbEntry+verge-parallelEdge;

enum class Style { Garden, Parallel, Angled, Steep, Perpendicular };

struct Stalls {
    double first,pitch,depth;
    int count;
    double at(int i) const { return first+pitch*i; }
};

struct Row {
    Style style;
    double length;
    bool curb=false;
    bool parking() const { return style!=Style::Garden; }
    double edge() const {
        if (curb) return style==Style::Parallel ? curbParallel : width*.5;
        return style==Style::Parallel ? parallelEdge : hedge;
    }
    double entry() const { return curb ? curbEntry : verge; }
    double lamp() const { return curb ? (walk+hedge)*.5 : 2.74; }
    double treeLine() const { return curb ? 9.6 : 5.85; }
    double angle() const {
        switch (style) {
        case Style::Angled: return std::numbers::pi/4.;
        case Style::Steep: return std::numbers::pi/3.;
        case Style::Perpendicular: return std::numbers::pi/2.;
        default: return 0.;
        }
    }

    // Break parking up with a raised tree island between each group.
    int groups() const { return std::max(1,int(std::round((length-4.)/21.))); }
    double pitch() const { return (length-4.)/groups(); }
    double tree(int i) const { return 2.+pitch()*i; }
    double start(int i) const { return tree(i)+1.55; }
    double end(int i) const { return tree(i+1)-1.55; }
    double seat(int group,int side) const { return tree(group)+pitch()*(side>0 ? .25 : .75); }
    int groupAt(double t) const { return std::clamp(int((t-2.)/pitch()),0,groups()-1); }
    bool recess(double t,int side) const {
        return !parking() && std::abs(t-seat(groupAt(t),side))<benchHalf;
    }
    Stalls stalls(int group) const {
        const double a=angle();
        const double step=a>0. ? 2.92/std::sin(a) : 6.45;
        // Project both the length and beam of the longest allowed car
        // onto the kerb, leaving room before the next tree island.
        const double guard=2.7*std::cos(a)+1.08*std::sin(a)+.38;
        const double space=end(group)-start(group)-2.*guard;
        const int n=std::max(0,1+int(std::floor(space/step)));
        const double first=.5*(end(group)+start(group)-(n-1)*step);
        return {first,step,(edge()+entry())*.5,n};
    }
    bool bay(double t) const {
        if (!parking()) return false;
        const int i=groupAt(t);
        return t>=start(i) && t<=end(i);
    }
};

struct Strip {
    Point centre,forward;
    double halfLength,halfWidth=verge;

    // Test a swept centre line against a median, expanding by the
    // vehicle beam or the width of an intersecting street. The only
    // possible separating axes are the median axes and the line normal.
    bool overlaps(Point from,Point to,double margin) const {
        const double half=halfLength+margin,side=halfWidth+margin;
        const auto d=.5*(from+to)-centre,delta=.5*(to-from);
        const Point right(-forward.y,forward.x);
        const double x=glm::dot(d,forward),dx=glm::dot(delta,forward);
        if (std::abs(x)>half+std::abs(dx)) return false;
        const double y=glm::dot(d,right),dy=glm::dot(delta,right);
        if (std::abs(y)>side+std::abs(dy)) return false;
        return std::abs(x*dy-y*dx)<=side*std::abs(dx)+half*std::abs(dy);
    }
};

struct Block {
    Point from,forward,right;
    double length;
    std::uint64_t seed;

    bool curb;
    Block(Point a,Point b,bool outer=false):curb(outer) {
        length=glm::distance(a,b);
        forward=length>0. ? (b-a)/length : Point(1.,0.);
        right={-forward.y,forward.x};
        from=a+forward*setback;
        length-=2.*setback;
        seed=rng::hash(0xE591A,std::llround(a.x),std::llround(a.y),std::llround(b.x),std::llround(b.y));
    }
    bool active() const { return length>=18.; }
    Point at(double t,double d) const { return from+forward*t+right*d; }
    double travel() const { return curb ? curbLane : lane; }
    double margin() const { return curb ? width*.5 : verge; }
    Strip envelope() const { return {at(.5*length,0.),forward,.5*length,margin()}; }
    template<class Visit> void islands(Visit visit) const {
        if (!curb) return visit(envelope());
        visit(Strip{at(.5*length,0.),forward,.5*length,hedge});
        for (const int side:{1,-1}) {
            const double half=(width*.5-curbEntry)*.5;
            visit(Strip{at(.5*length,side*(curbEntry+half)),forward,.5*length,half});
        }
    }
    Row row(int side) const {
        const auto choice=seed%10;
        if (!curb && (choice<4 || (choice<7 && side==((seed>>9)&1 ? -1 : 1))))
            return {Style::Garden,length};
        return {Style(1+rng::hash(seed,side,0xC4A)%4),length,curb};
    }
    bool paved(Point point) const {
        const auto delta=point-from;
        const double t=glm::dot(delta,forward),d=glm::dot(delta,right);
        const double x=std::abs(d);
        if (t<0. || t>length || x<=walk || x>=margin()) return true;
        if (curb && x<curbEntry) return x>=hedge;
        const int side=d>0. ? 1 : -1;
        const auto bed=row(side);
        if (!bed.parking()) return x<benchEdge && bed.recess(t,side);
        return (curb ? x<bed.edge() : x>bed.edge()) && bed.bay(t);
    }
};

inline bool paved(const Road& road,Point point) {
    if (!divided(road)) return true;
    for (std::size_t i=1;i<road.pts.size();++i) {
        const Block block(road.pts[i-1],road.pts[i],curbside(road));
        if (block.active() && !block.paved(point)) return false;
    }
    return true;
}
}
