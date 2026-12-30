#pragma once

#include "ridge_search.hpp"
#include "terrain.hpp"

namespace town::mountain::ridge {

inline Traverse blend(const Traverse& a,const Traverse& b,double t) {
    return {glm::mix(a.p,b.p,t),glm::mix(a.height,b.height,t)};
}

// Increase resolution without changing the branch angles at the two
// roads. Trimming a turn slightly shortens the climb, so leave margin
// in the survey slope for the final profile.
inline void roundBends(std::vector<Traverse>& path,int iterations) {
    for (int n=0;n<iterations;++n) {
        std::vector<Traverse> next;
        next.reserve(path.size()*2);
        next.push_back(path.front());
        for (std::size_t k=1;k<path.size();++k) {
            next.push_back(blend(path[k-1],path[k],.25));
            next.push_back(blend(path[k-1],path[k],.75));
        }
        next.push_back(path.back());
        path=std::move(next);
    }
}

inline std::vector<Traverse> sample(const std::vector<Traverse>& path,double step) {
    double length=0.;
    std::vector<double> arc{0.};
    for (std::size_t k=1;k<path.size();++k) {
        length+=glm::distance(path[k-1].p,path[k].p);
        arc.push_back(length);
    }
    const int count=std::max(2,int(std::ceil(length/step)));
    std::vector<Traverse> result{path.front()};
    result.reserve(count+1);
    std::size_t seg=1;
    for (int k=1;k<count;++k) {
        const double s=length*k/count;
        while (seg+1<path.size() && arc[seg]<s) ++seg;
        result.push_back(blend(path[seg-1],path[seg],(s-arc[seg-1])/(arc[seg]-arc[seg-1])));
    }
    result.push_back(path.back());
    return result;
}

// Shift the route across the slope before cutting rock or raising piers.
// A coherent move of several neighbouring knots avoids local zigzags.
// Lock the last two knots so the mouths keep their junction angles.
inline void contour(const terrain::Island& land,std::vector<Traverse>& line) {
    std::vector<Point> offset(line.size(),Point(0.));
    for (int pass=0;pass<3;++pass) {
        for (std::size_t i=2;i+2<line.size();++i) {
            const auto& p=line[i];
            const double h=land.ground(p.p);
            const double cut=h-p.height;
            if (cut>-12. && cut<4.) { offset[i]=Point(0.); continue; }
            const auto d=glm::normalize(line[i+1].p-line[i-1].p);
            const Point normal(-d.y,d.x);
            const double change=land.ground(p.p+normal*12.)-land.ground(p.p-normal*12.);
            const double slope=change/24.;
            const double correction=-cut*slope/(slope*slope+.052);
            const auto leg=p.p-line[i-1].p,end=line[i+1].p-p.p;
            const double bend=glm::dot(glm::normalize(leg),glm::normalize(end));
            const double limit=std::min(16.,.58*std::min(glm::length(leg),glm::length(end)))*
                               glm::smoothstep(.2,.94,bend);
            offset[i]=normal*glm::clamp(correction,-limit,limit);
        }
        for (std::size_t i=2;i+2<line.size();++i) {
            const auto shift=.4*offset[i]+.23*(offset[i-1]+offset[i+1])+.07*(offset[i-2]+offset[i+2]);
            line[i].p+=shift;
        }
    }
}

inline std::vector<Point> roadway(const std::vector<Traverse>& path) {
    const auto smooth=sample(path,4.65);
    std::vector<Point> line;
    line.reserve(smooth.size());
    for (const auto& k:smooth) {
        const auto n=line.size();
        if (n>=2) {
            const auto d=line[n-1]-line[n-2],e=k.p-line[n-1];
            if (glm::dot(d,e)<.914*glm::length(d)*glm::length(e)) return {};
        }
        line.push_back(k.p);
    }
    return line;
}

inline std::vector<Point> alignment(const terrain::Island& land,const std::vector<Traverse>& path) {
    auto smooth=path;
    roundBends(smooth,3);
    smooth=sample(smooth,23.);
    contour(land,smooth);
    // Tighten the slope corrections into a fair curve. This guards
    // against a knot being pushed back along the inside of a hairpin.
    for (int pass=0;pass<4;++pass) {
        auto shifted=smooth;
        for (std::size_t k=2;k+2<smooth.size();++k) {
            const auto prev=smooth[k-1].p,next=smooth[k+1].p;
            shifted[k].p=glm::mix(smooth[k].p,.5*(prev+next),.26);
        }
        smooth=std::move(shifted);
    }
    roundBends(smooth,4);
    return roadway(smooth);
}

}
