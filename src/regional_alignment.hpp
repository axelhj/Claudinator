#pragma once

#include "regional_stations.hpp"

#include <array>
#include <limits>

namespace town::regional::running {

// The survey follows the populated mainland rather than consuming the
// length budget in a featureless loop through the uninhabited interior.
// Estimate the width of the settlement belt at successive latitudes.
// Separate arms have different end points and different turn radii.
inline auto corridor(const Plan& plan,const std::vector<Anchor>& platforms,unsigned variant) {
    std::array<Point,33> guides{{
        {.025,0},{.013,176},{.055,329},{.14,392},{.217,345},{.216,177},
        {.189,21},{.23,-125},{.19,-214},{.27,-283},{.381,-251},
        {.412,-134},{.373,63},{.45,192},{.51,232},{.579,193},{.60,88},
        {.612,-82},{.57,-204},{.661,-266},{.763,-226},{.81,-93},
        {.777,72},{.813,235},{.898,292},{.972,219},{1.,53},
        {.958,-121},{1.,-277},{.927,-370},{.613,-439},{.201,-416},{.039,-287}
    }};
    Rng rng(rng::hash(plan.seed(),0x5241494C));
    const auto& land=plan.island();
    const auto x=-land.beachDir(),z=normal(x)*(rng.range(0,1)?1.:-1.);
    // Keep the same side of the main population belt on a retry. Only
    // displace the individual guides, never mirror the entire route.
    if (variant) rng=Rng(rng::hash(plan.seed(),0x5241494C+variant));
    std::vector<Point> belt;
    for (const auto& stop:platforms) {
        const auto d=(stop.p-land.mainCentre())*.001;
        if (glm::dot(d,x)>0.) belt.emplace_back(glm::dot(d,x),glm::dot(d,z));
    }
    for (auto& p:guides) {
        const double y=p.y+rng.uniform(-15.f,15.f);
        std::vector<double> span;
        for (auto v:belt) if (std::abs(v.y-y)<95.) span.push_back(v.x);
        std::sort(span.begin(),span.end());
        const double near=134.-72.*glm::smoothstep(80.,220.,std::abs(y))+y*y/1720.,far=542.-y*y/815.;
        const double low=span.size()<6 ? near : std::max(near,span[span.size()/18]);
        const double high=span.size()<6 ? far : span[span.size()*17/18];
        const double width=std::max(260.,high-low);
        const double f=p.x+rng.uniform(-.023f,.023f);
        p=(x*(low+width*f)+z*y)*1000.;
    }
    return guides;
}

inline Point cubic(Point a,Point b,Point da,Point db,double u) {
    const double s=1.-u;
    return a+(b-a)*((3.-2.*u)*u*u)+(da*s-db*u)*(u*s);
}

struct Guide {
    std::vector<Point> pts;
    std::vector<std::pair<std::size_t,Anchor>> stops;
    double length=0.;
};

inline Guide guide(const Plan& plan,const std::vector<Anchor>& platforms,const auto& controls,double scale) {
    const auto control=[&](std::size_t i) {
        return plan.island().mainCentre()+controls[i%controls.size()]*scale;
    };
    std::vector<Anchor> anchors,nominal;
    for (std::size_t i=0;i<controls.size();++i) {
        const auto a=control(i),b=control(i+1);
        const auto da=(b-control(i+controls.size()-1))*.5,db=(control(i+2)-a)*.5;
        const int steps=std::max(2,int(std::round(glm::distance(a,b)/33700.)));
        for (int j=0;j<steps;++j) {
            const double u=double(j)/steps;
            const auto p=cubic(a,b,da,db,u);
            const auto tangent=glm::normalize(cubic(a,b,da,db,u+.001)-cubic(a,b,da,db,u-.001));
            Anchor best{p,tangent};
            double score=1.;
            for (const auto& stop:platforms) {
                const auto delta=stop.p-p;
                if (std::abs(delta.x)>21800. || std::abs(delta.y)>21800.) continue;
                const double dot=glm::dot(tangent,stop.along);
                if (dot<.45) continue;
                const double across=glm::dot(normal(tangent),delta);
                const double along=glm::dot(tangent,delta);
                const double cost=across*across/4.25e8+along*along/2.5e8+.34*(1.-dot);
                if (cost>=score) continue;
                if (std::any_of(anchors.begin(),anchors.end(),[&](const auto& s) {
                    return s.town==stop.town || glm::distance(stop.p,s.p)<17500.;
                })) continue;
                best=stop;
                score=cost;
            }
            anchors.push_back(best);
            nominal.push_back({p,tangent});
        }
    }

    // A tangent chosen for a village can point back at a preceding
    // deviation. Keep each chord moving forward at both ends so the
    // approach never curls back across its own track.
    for (int pass=0;pass<2;++pass) for (std::size_t i=0;i<anchors.size();++i) {
        const auto j=(i+1)%anchors.size();
        const auto d=anchors[j].p-anchors[i].p;
        const double limit=.12*glm::length(d);
        if (glm::dot(anchors[i].along,d)<limit || glm::dot(anchors[j].along,d)<limit) {
            anchors[i]=nominal[i];
            anchors[j]=nominal[j];
        }
    }
    Guide path;
    for (std::size_t i=0;i<anchors.size();++i) {
        const auto& a=anchors[i];
        const auto& b=anchors[(i+1)%anchors.size()];
        const auto start=a.p+a.along*(a.town>=0?1000.:0.);
        const auto end=b.p-b.along*(b.town>=0?1000.:0.);
        const double length=glm::distance(start,end);
        if (a.town>=0) {
            path.stops.emplace_back(path.pts.size(),a);
            path.pts.push_back(a.p);
        }
        const int n=std::max(2,int(std::round(length/910.)));
        for (int j=0;j<n;++j)
            path.pts.push_back(cubic(start,end,a.along*length,b.along*length,double(j)/n));
        if (b.town>=0) path.pts.push_back(end);
    }
    for (std::size_t i=0;i<path.pts.size();++i)
        path.length+=glm::distance(path.pts[i],path.pts[(i+1)%path.pts.size()]);
    return path;
}

// Select the best fit once stations have displaced the nominal corridor.
// A small allowance covers local detours around pads and reservations.
inline Guide fit(const Plan& plan,const std::vector<Anchor>& platforms,unsigned variant) {
    constexpr double target=3968000.;
    const auto controls=corridor(plan,platforms,variant);
    auto best=guide(plan,platforms,controls,1.);
    double lo=.70,hi=1.15,scale=1.;
    double length=best.length;
    for (int i=0;i<10 && std::abs(best.length-target)>2500.;++i) {
        if (length<target) lo=scale;
        else hi=scale;
        const double guard=(hi-lo)*.08;
        scale=std::clamp(scale*target/length,lo+guard,hi-guard);
        auto trial=guide(plan,platforms,controls,scale);
        length=trial.length;
        if (std::abs(length-target)<std::abs(best.length-target)) best=std::move(trial);
    }
    return best;
}

}
