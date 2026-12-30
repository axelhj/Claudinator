#pragma once

#include "province_path.hpp"
#include "regional_service.hpp"

namespace town::province::rail {

struct Halt {
    Point at;
    int road,town,population;
};
struct Path {
    Railway line;
    regional::running::Guide approach;
};

struct Axis {
    Point point,along;
    bool pin=false;
};

// Pin the approach to each border normal before turning toward a town.
// The two tracks of the loop follow the same course on both sides of
// the seam. The outbound station lies beside the actual public road.
inline bool half(std::vector<Axis>& axis,Point from,Point edge,Point out) {
    const auto distance=glm::distance(from,edge);
    if (distance<9000. || glm::dot(edge-from,out)<4000.) return false;
    const auto q=edge-out*1700.;
    const auto dir=glm::normalize(q-from);
    const auto p=from+dir*550.;
    const double lead=std::min(glm::distance(p,q)*.4,14000.);
    const int count=std::max(40,int(std::ceil(distance/410.)));
    axis.push_back({from,dir});
    for (int i=0;i<=count;++i) {
        const double t=double(i)/count;
        const auto a=glm::mix(p,p+dir*lead,t),b=glm::mix(p+dir*lead,q-out*lead,t),c=glm::mix(q-out*lead,q,t);
        const auto u=glm::mix(a,b,t),v=glm::mix(b,c,t);
        if (glm::distance(v,u)<1.) return false;
        axis.push_back({glm::mix(u,v,t),glm::normalize(v-u)});
    }
    axis.push_back({edge,out});
    return true;
}

inline std::vector<Axis> alignment(Halt a,Halt b,const Outlet* outlet) {
    std::vector<Axis> axis;
    if (outlet) {
        std::vector<Axis> back;
        if (!half(axis,a.at,outlet->at,outlet->outward) ||
            !half(back,b.at,outlet->at,-outlet->outward)) return {};
        back.pop_back();
        for (auto k=back.rbegin();k!=back.rend();++k) axis.push_back({k->point,-k->along});
    } else {
        const double length=glm::distance(a.at,b.at);
        if (length<6400.) return {};
        const auto dir=(b.at-a.at)/length;
        const int steps=int(std::ceil(length/410.));
        for (int k=0;k<=steps;++k) axis.push_back({glm::mix(a.at,b.at,double(k)/steps),dir});
    }
    return axis;
}

struct Loop {
    std::vector<Point> pts;
    std::vector<double> arc;
    void append(Point p) {
        arc.push_back(pts.empty() ? 0. : arc.back()+glm::distance(pts.back(),p));
        pts.push_back(p);
    }
    void bend(Axis end,double offset,double radius,double sign) {
        const auto n=side(end.along)*sign;
        const auto centre=end.point+end.along*500.+n*(offset+radius);
        constexpr int count=54;
        for (int k=0;k<=count;++k) {
            const double angle=3.141592653589793*double(k)/count;
            append(centre+(end.along*std::sin(angle)-n*std::cos(angle))*radius);
        }
    }
    Railway resample() const {
        Railway line;
        const double length=arc.back();
        const auto n=std::size_t(std::round(length/27.));
        line.step=length/double(n);
        line.pts.reserve(n);
        std::size_t k=0;
        for (std::size_t i=0;i<n;++i) {
            const double s=line.step*i;
            while (arc[k+1]<s) ++k;
            line.pts.push_back(glm::mix(pts[k],pts[k+1],(s-arc[k])/(arc[k+1]-arc[k])));
        }
        return line;
    }
};

inline std::optional<Path> makePath(const Survey& front,const Survey& back,
                                    Halt first,Halt last,const Outlet* edge,int sign,double offset) {
    const auto axis=alignment(first,last,edge);
    if (axis.empty()) return {};
    constexpr double radius=410.;
    Loop loop;
    const auto point=[&](Axis p,double shift) { return p.point+side(p.along)*(shift*sign); };
    for (auto p:axis) loop.append(point(p,offset));
    const double finish=loop.arc.back();
    loop.bend(axis.back(),offset,radius,sign);
    for (auto k=axis.rbegin();k!=axis.rend();++k) loop.append(point(*k,offset+radius*2.));
    loop.bend({axis.front().point,-axis.front().along},-offset-radius*2.,radius,sign);
    loop.append(loop.pts.front());
    for (std::size_t k=1;k<loop.pts.size();++k) {
        const auto a=loop.pts[k-1],b=loop.pts[k];
        if (!front.dry(a,b,24.,440.) && !back.dry(a,b,24.,440.)) return {};
        if (k>1) {
            const auto prior=a-loop.pts[k-2],next=b-a;
            if (glm::dot(prior,next)<.958*glm::length(prior)*glm::length(next)) return {};
        }
    }
    Path path;
    auto& line=path.line;
    line=loop.resample();
    const auto station=[&](double arc,Halt site) {
        auto k=std::size_t(std::round(arc/line.step));
        line.stations.push_back({line.step*k,site.town,-sign});
        regional::running::Anchor stop{line.pts[k],line.dir(line.step*k),site.town,-sign};
        stop.walk.to=site.at;
        stop.walk.road=site.road;
        path.approach.stops.emplace_back(k,stop);
    };
    station(0.,first);
    station(finish,last);
    return path;
}

}
