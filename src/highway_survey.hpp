#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace town::survey {

// A broad deviation may itself be obstructed by a rail reserve or by
// another ridge. Only those exceptional valleys need a finer survey.
// Compare neighbouring alignments at each cross-section, retaining the
// direction of travel so rapid reversals are expensive. Bounds depend
// on the local problem, never on the length of the continent.
template<class Height,class Clear,class Cost>
void surveySaddle(glm::dvec2 a,glm::dvec2 b,const Height& elevation,const Clear& clear,
                  const Cost& cost,std::vector<glm::dvec2>& chosen,double& best) {
    using P=glm::dvec2;
    const auto length=glm::length(b-a);
    if (length>40000. || length<2400.) return;
    const int count=int(std::ceil(length/320.));
    const auto step=(b-a)/double(count);
    const auto side=P(-step.y,step.x)*.69;
    const int edge=std::min(count/2,36),width=2*edge+1;
    struct Probe {
        double price[5]={1.e20,1.e20,1.e20,1.e20,1.e20};
        int previous[5]={};
        double height=0.;
    };
    std::vector<Probe> samples((count+1)*width);
    const auto at=[&](int i,int j)->Probe& {return samples[i*width+edge+j];};
    const auto point=[&](int i,int j) {return a+double(i)*step+double(j)*side;};
    at(0,0).price[2]=0.;
    at(0,0).height=elevation(a);
    for (int i=1;i<=count;++i) {
        const int half=std::min({(i-1)*2,(count-i)*2,edge});
        for (int j=-half;j<=half;++j) {
            auto& out=at(i,j);
            const auto v=point(i,j);
            if (!clear(v,43.)) continue;
            out.height=elevation(v);
            for (int d=-2;d<=2;++d) {
                if (std::abs(j-d)>edge) continue;
                const auto& from=at(i-1,j-d);
                double start=best;
                int dir=0;
                for (int k=std::max(-2,d-1);k<=std::min(2,d+1);++k) {
                    const double candidate=from.price[k+2]+160.*std::abs(d-k);
                    if (candidate<start) start=candidate,dir=k;
                }
                if (start>=best) continue;
                const auto u=point(i-1,j-d),mid=.5*(u+v);
                const double run=glm::length(v-u);
                if (!clear(mid,.5*run+24.)) continue;
                const double h=elevation(mid);
                out.price[d+2]=start+cost(run*.5,h-from.height)+cost(run*.5,out.height-h);
                out.previous[d+2]=dir;
            }
        }
    }
    const auto& end=at(count,0);
    int d=0;
    for (int k:{-1,1}) if (end.price[k+2]<end.price[d+2]) d=k;
    if (end.price[d+2]>=best) return;
    std::vector<P> route(count+1);
    int j=0;
    for (int i=count;i>=1;--i) {
        route[i]=point(i,j);
        const auto previous=at(i,j).previous[d+2];
        j-=d;
        d=previous;
    }
    route.front()=a;
    route.back()=b;
    // Smooth only in the transverse direction, then repeat the exact
    // reserve and grade checks at the displaced locations.
    for (int pass=0;pass<6;++pass) {
        auto old=route;
        for (int i=1;i<count;++i) route[i]=old[i]*.5+(old[i-1]+old[i+1])*.25;
        double price=0.,h=elevation(a);
        for (int i=1;i<=count;++i) {
            const auto mid=.5*(route[i]+route[i-1]);
            const double run=glm::length(route[i]-route[i-1]);
            if (!clear(mid,run*.5+24.)) { price=best; break; }
            const double half=elevation(mid),z=elevation(route[i]);
            price+=cost(run*.5,half-h)+cost(run*.5,z-half);
            h=z;
        }
        if (price<best) best=price,chosen=route;
    }
}

// Intercity waypoints can be 22 km apart. A single unsurveyed summit
// between them can raise the entire highway above the following valley.
// Test broad deviations on the final centreline, before inserting any
// road connections, ports or bridge surveys. Keep both endpoints fixed.
template<class Height,class Clear>
void bypassRidges(std::vector<glm::dvec2>& line,const Height& elevation,const Clear& clear) {
    if (line.size()<5) return;
    std::vector<double> arc{0.},height{elevation(line.front())};
    std::vector<std::size_t> steep;
    for (std::size_t i=1;i<line.size();++i) {
        const double ds=glm::distance(line[i],line[i-1]);
        arc.push_back(arc.back()+ds);
        const double h=elevation(line[i]);
        if (std::abs(h-height.back())>std::max(28.,.165*ds)) steep.push_back(i);
        height.push_back(h);
    }
    if (steep.empty()) return;
    using P=glm::dvec2;
    std::vector<P> replacement;
    std::size_t used=0;
    for (std::size_t i=0;i<steep.size();) {
        auto first=steep[i]-1,last=steep[i++];
        while (i<steep.size() && arc[steep[i]]-arc[last]<3200.) last=steep[i++];
        const auto start=first,finish=last;
        while (first>used && arc[start]-arc[first]<6500.) --first;
        while (last+1<line.size() && arc[last]-arc[finish]<6500. &&
               (i==steep.size() || arc[last]<.5*(arc[finish]+arc[steep[i]]))) ++last;
        const double span=arc[last]-arc[first];
        const auto delta=line[last]-line[first];
        if (span<2400. || glm::length(delta)<.77*span) continue;
        const auto lateral=glm::normalize(P(-delta.y,delta.x));
        // Penalise the metres of infeasible climb or descent. A detour
        // through a valley should win even when it adds a few kilometres.
        const auto cost=[](double run,double rise) {
            const double excess=std::max(0.,std::abs(rise)-run*.09);
            return run+excess*(32.+440.*excess/std::max(run,1.));
        };
        double best=0.;
        for (auto k=first+1;k<=last;++k) best+=cost(arc[k]-arc[k-1],height[k]-height[k-1]);
        std::vector<P> chosen;
        for (double width:{.04,.09,.16,.25,.36,.48,.62}) for (double direction:{-1.,1.}) {
            if (width*span>16500.) continue;
            std::vector<P> path{line[first]};
            double value=0.,h=height[first];
            for (auto k=first+1;k<=last && value<best;++k) {
                const double t=(arc[k]-arc[first])/span;
                const double wave=std::sin(t*3.141592653589793);
                const auto p=k==last ? line[last] : line[k]+lateral*(direction*width*span*wave*wave);
                const auto a=path.back();
                const int parts=std::max(1,int(std::ceil(glm::distance(p,a)/460.)));
                for (int j=1;j<=parts;++j) {
                    const auto q=j==parts ? p : glm::mix(a,p,double(j)/parts);
                    const auto mid=(q+path.back())*.5;
                    const double run=glm::distance(q,path.back());
                    if (run<.1 || !clear(mid,run*.5+24.)) { value=best; break; }
                    const double halfway=elevation(mid),end=elevation(q);
                    value+=cost(run*.5,halfway-h)+cost(run*.5,end-halfway);
                    h=end;
                    path.push_back(q);
                }
            }
            if (value<best) {
                chosen=std::move(path);
                best=value;
            }
        }
        if (best>span*1.40)
            surveySaddle(line[first],line[last],elevation,clear,cost,chosen,best);
        if (chosen.empty()) continue;
        replacement.insert(replacement.end(),line.begin()+used,line.begin()+first);
        replacement.insert(replacement.end(),chosen.begin(),chosen.end()-1);
        used=last;
    }
    if (!replacement.empty()) {
        replacement.insert(replacement.end(),line.begin()+used,line.end());
        line.swap(replacement);
    }
}

}
