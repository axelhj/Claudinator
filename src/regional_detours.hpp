#pragma once

#include "regional_alignment.hpp"

namespace town::regional::running {

// A banded shortest path can move either side of a reserved village,
// reservoir, runway or cliff. It must come back to the surveyed platform
// on its prescribed tangent. Backtrack only once for the winning chord.
inline bool route(const terrain::Island& land,const Reservations& sites,Guide& path,Point& blocked) {
    constexpr int mid=76,lanes=mid*2+1;
    constexpr double stride=420.,inf=1.e16;
    const auto n=path.pts.size();
    if (path.stops.size()<2) return false;
    std::size_t first=path.stops.front().first;
    const auto index=[&](std::size_t k){return (k+first)%n;};
    std::vector<Point> lateral(n);
    std::vector<double> elevation(n);
    std::vector<bool> fixed(n);
    for (const auto& stop:path.stops)
        for (int j=-1;j<=1;++j) fixed[(n+stop.first+j)%n]=true;
    // Close the search on a clear piece of plain. Platform approaches
    // are a strong preference, not a hard constraint. If a runway or
    // town blocks an approach the path can divert past the stop.
    for (std::size_t i=0;i<n;++i) {
        if (fixed[i] || land.shore(path.pts[i])<5000.) continue;
        bool clear=true;
        for (int j=-16;j<=16 && clear;++j)
            clear=sites.clear(path.pts[(i+n+j)%n],path.pts[(i+n+j+1)%n],150.);
        if (clear) { first=i; break; }
    }
    for (std::size_t i=0;i<n;++i) {
        const auto d=path.pts[(i+1)%n]-path.pts[(i+n-1)%n];
        lateral[i]=normal(glm::normalize(d))*stride;
        elevation[i]=land.height(path.pts[i]);
    }
    const auto point=[&](std::size_t i,int lane) {
        return path.pts[i]+lateral[i]*double(lane-mid);
    };
    struct Row {
        std::array<double,lanes> height,cost;
        Row() { cost.fill(std::numeric_limits<double>::infinity()); }
    };
    std::vector<std::array<unsigned char,lanes>> back(n+1);
    Row prev;
    prev.cost[mid]=0.;
    prev.height.fill(elevation[first]);
    for (std::size_t k=1;k<=n;++k) {
        const auto i=index(k),j=index(k-1);
        const auto chord=path.pts[i]-path.pts[j];
        const bool steep=std::abs(elevation[j]-elevation[i])>36. ||
                         std::abs(elevation[(i+1)%n]-elevation[i])>36.;
        const bool coast=land.shore(path.pts[i])<22500.;
        Row row;
        row.height.fill(elevation[i]);
        bool found=false;
        for (int x=k==n?mid:0;x<=(k==n?mid:lanes-1);++x) {
            const auto p=point(i,x);
            if (coast && land.shore(p)<80.) continue;
            if (steep && x!=mid) row.height[x]=land.height(p);
            for (int y=std::max(0,x-1);y<=std::min(lanes-1,x+1);++y) {
                if (prev.cost[y]>=inf) continue;
                const auto q=point(j,y);
                const double len=glm::distance(q,p);
                if (len<390. || len>1530. || glm::dot(p-q,chord)<.26*glm::dot(chord,chord)) continue;
                const double drop=std::abs(row.height[x]-prev.height[y]);
                const double rise=std::max(0.,drop-.039*len);
                const double miss=fixed[i] && x!=mid?25000.:0.;
                const double cost=prev.cost[y]+std::abs(x-mid)*.38+(x==y?0.:2.6)+rise*rise/170.+miss;
                if (cost>=row.cost[x]) continue;
                if (!sites.clear(q,p,fixed[i] || fixed[j]?36.:190.)) continue;
                row.cost[x]=cost;
                back[k][x]=static_cast<unsigned char>(y);
                found=true;
            }
        }
        if (!found) { blocked=path.pts[i]; return false; }
        prev=row;
    }
    int x=mid;
    for (std::size_t k=n;k>0;--k) {
        const auto i=index(k);
        path.pts[i]=point(i,x);
        if (x!=mid) fixed[i]=false;
        x=back[k][x];
    }
    std::erase_if(path.stops,[&](const auto& stop) {
        const auto k=stop.first;
        return !fixed[(k+n-1)%n] || !fixed[k] || !fixed[(k+1)%n];
    });
    return path.stops.size()>=2;
}

// The cubic B-spline stays inside the control polygon around corners,
// has a continuous tangent, and passes straight through each platform.
inline bool resample(const Guide& path,const Reservations& sites,Railway& r,Point& blocked) {
    const auto n=path.pts.size();
    struct Sample { Point p; double s; };
    std::vector<Sample> samples;
    samples.reserve(125000);
    std::vector<std::pair<double,Anchor>> stops;
    for (std::size_t i=0;i<n;++i) {
        const auto p=[&](int k){return path.pts[(i+n+k)%n];};
        const Point a=(p(-1)+4.*p(0)+p(1))/6.,b=(p(0)+4.*p(1)+p(2))/6.;
        const auto da=(p(1)-p(-1))*.5,db=(p(2)-p(0))*.5;
        const int steps=std::max(3,int(std::ceil(glm::distance(a,b)/36.)));
        for (int j=0;j<steps;++j) {
            const auto q=cubic(a,b,da,db,double(j)/steps);
            const double arc=samples.empty()?0.:samples.back().s+glm::distance(q,samples.back().p);
            if (!j && stops.size()<path.stops.size() && path.stops[stops.size()].first==i)
                stops.emplace_back(arc,path.stops[stops.size()].second);
            samples.push_back({q,arc});
        }
    }
    const double length=samples.back().s+glm::distance(samples.front().p,samples.back().p);
    samples.push_back({samples.front().p,length});
    const auto count=std::size_t(std::round(length/23.));
    r.step=length/count;
    r.pts.reserve(count);
    std::size_t k=0;
    for (std::size_t i=0;i<count;++i) {
        const double s=r.step*i;
        while (k+2<samples.size() && samples[k+1].s<s) ++k;
        const auto [a,x]=samples[k];
        const auto [b,y]=samples[k+1];
        const auto q=glm::mix(a,b,(s-x)/(y-x));
        if (i && !sites.clear(r.pts.back(),q,0.)) { blocked=q; return false; }
        r.pts.push_back(q);
    }
    for (const auto& [s,st]:stops) {
        const auto centre=std::size_t(std::lround(s/r.step))%count;
        r.stations.push_back({centre*r.step,st.town,st.side});
        // Through the turnout align the nearest samples exactly with
        // the station tangent, blending the approaches over 150 m.
        const Point q=st.p+st.along*(std::round(s/r.step)*r.step-s);
        for (int j=-21;j<=21;++j) {
            const auto i=(centre+count+j)%count;
            const double t=glm::smoothstep(14.,21.,double(std::abs(j)));
            r.pts[i]=glm::mix(q+st.along*(j*r.step),r.pts[i],t);
        }
    }
    return true;
}

}
