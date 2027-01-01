#pragma once
#include "rng.hpp"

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

// Ascent and descent each need enough run to reach the next crest.
// Follow that feasible profile across the side of the ridge. Measure
// both flanks, move a band of knots together, and repeat as the slope
// rotates. Leave the first and last bearings fixed at each junction.
inline void followSlope(const terrain::Island& land,std::vector<Traverse>& path) {
    const auto n=path.size();
    std::vector<double> ground(n),upper(n),lower(n),step(n);
    std::vector<Point> move(n,Point(0.)),station(n);
    for (int pass=0;pass<4;++pass) {
        for (std::size_t i=0;i<n;++i) {
            const auto p=path[i].p;
            if (!pass || station[i]!=p) {
                station[i]=p;
                ground[i]=i && i+1<n ? land.ground(p) : path[i].height;
            }
            upper[i]=lower[i]=ground[i];
            if (i) step[i]=glm::distance(p,path[i-1].p);
        }
        const auto reach=[&](std::size_t i,std::size_t j,double ds) {
            upper[i]=std::max(upper[i],upper[j]-.16*ds);
            lower[i]=std::min(lower[i],lower[j]+.16*ds);
        };
        for (std::size_t i=1;i<n;++i) reach(i,i-1,step[i]);
        for (std::size_t i=n-1;i>0;--i) reach(i-1,i,step[i]);
        for (std::size_t i=2;i+2<n;++i) {
            const double level=glm::mix(lower[i],upper[i],.41);
            const double rise=level-ground[i];
            move[i]=Point(0.);
            if (rise<2.8 && rise> -4.) continue;
            const auto through=path[i+1].p-path[i-1].p;
            if (glm::dot(through,through)<.01) continue;
            const auto tangent=glm::normalize(through);
            const auto side=Point(-tangent.y,tangent.x);
            const auto p=path[i].p;
            const double slope=(land.ground(p+side*9.)-land.ground(p-side*9.))/18.;
            const double dx=rise*slope/(slope*slope+.032);
            const auto limit=std::min(8.,.34*std::min(step[i],step[i+1]));
            move[i]=side*glm::clamp(dx,-limit,limit);
        }
        for (std::size_t i=2;i+2<n;++i) {
            path[i].p+=.29*move[i]+.22*(move[i-1]+move[i+1])+.135*(move[i-2]+move[i+2]);
        }
    }
}

// Moving the middle of a corner straight toward its chord shrinks a
// hairpin and can make its radius even tighter. Let both arms move
// outwards as the apex moves in. Redistribute samples along the curve
// so closely spaced knots retain their share of the turn.
inline void widen(std::vector<Traverse>& path) {
    // Keep the ordinary climb broad. A few switchback routes can
    // follow a 29 m radius contour through a tight turn in 80 metres.
    constexpr double stride=11.5;
    const double radius=rng::hash(0x120D,int(path.front().p.x),int(path.front().p.y))%7 ? 56. : 29.;
    for (int pass=0;pass<16;++pass) {
        if (pass%3==0) path=sample(path,stride);
        auto shifted=path;
        std::vector<double> outward(path.size());
        const int stop=int(path.size())-2;
        bool tight=false;
        for (int i=2;i<stop;++i) {
            const auto leg=path[i].p-path[i-1].p,end=path[i+1].p-path[i].p;
            const auto a=glm::length(leg),b=glm::length(end);
            if (std::min(a,b)<.01) continue;
            const auto turn=glm::length(leg/a-end/b);
            const auto limit=(a+b)/(2.*radius);
            if (turn<=limit) continue;
            tight=true;
            const auto excess=1.-limit/turn;
            shifted[i].p+=(end*a-leg*b)*(.62*excess/(a+b));
            const auto sign=std::copysign(1.,leg.x*end.y-leg.y*end.x);
            for (int j=std::max(2,i-5);j<=std::min(stop-1,i+5);++j)
                outward[j]+=excess*sign*(1.-glm::smoothstep(0.,6.,double(std::abs(i-j))));
        }
        if (!tight) break;
        for (int i=2;i<stop;++i) if (outward[i]) {
            const auto span=path[i+1].p-path[i-1].p;
            const auto shift=std::clamp(outward[i]*.95,-3.,3.);
            shifted[i].p+=Point(span.y,-span.x)*(shift/std::max(.01,glm::length(span)));
        }
        path=std::move(shifted);
    }
}

inline std::vector<Point> roadway(const std::vector<Traverse>& path) {
    constexpr double stride=3.45;
    auto smooth=sample(path,stride);
    const auto minimumCosine=[&] {
        double lowest=1.;
        for (std::size_t i=2;i<smooth.size();++i) {
            const auto leg=smooth[i-1].p-smooth[i-2].p,end=smooth[i].p-smooth[i-1].p;
            const double scale=glm::length(leg)*glm::length(end);
            if (scale<.1) return -1.;
            lowest=std::min(lowest,glm::dot(leg,end)/scale);
        }
        return lowest;
    };
    // Landing a long viaduct on a flank can itself introduce a new
    // hairpin. Ease that bend, too, then repeat the clearance survey.
    if (minimumCosine()<.989) {
        widen(smooth);
        roundBends(smooth,3);
        smooth=sample(smooth,stride);
        if (minimumCosine()<.982) return {};
    }
    std::vector<Point> line;
    line.reserve(smooth.size());
    for (const auto& k:smooth) line.push_back(k.p);
    return line;
}

inline std::vector<Point> alignment(const terrain::Island& land,const std::vector<Traverse>& path) {
    auto smooth=path;
    roundBends(smooth,3);
    smooth=sample(smooth,23.);
    contour(land,smooth);
    followSlope(land,smooth);
    for (int pass=0;pass<4;++pass) {
        auto shifted=smooth;
        for (std::size_t k=2;k+2<smooth.size();++k) {
            const auto prev=smooth[k-1].p,next=smooth[k+1].p;
            shifted[k].p=glm::mix(smooth[k].p,.5*(prev+next),.26);
        }
        smooth=std::move(shifted);
    }
    roundBends(smooth,1);
    widen(smooth);
    roundBends(smooth,3);
    return roadway(smooth);
}

}
