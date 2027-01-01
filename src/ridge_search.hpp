#pragma once

#include "planning_batch.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <queue>
#include <vector>

namespace town::mountain::ridge {
using Point=glm::dvec2;

struct Mouth {
    Point p;
    std::array<Point,2> legs;
    double height;
    bool terminal=false;
};

struct Traverse {
    Point p;
    double height;
};

class Survey {
    static constexpr int bands=5;
    struct Label {
        float cost=1.e12f, level=0.f;
        int previous=-1;
    };
    struct Step {
        int dx,dz;
        Point direction;
        double run;
    };
    struct Join {
        double score;
        int a,b;
    };
    Point start_,axis_,side_;
    double pitch_;
    int nx_,nz_,lo_,origin_,finish_;
    std::array<Step,16> steps_;
    std::vector<double> terrain_;
    static int band(double fill) {
        return fill<-22. ? 0 : fill<-5. ? 1 : fill<9. ? 2 : fill<29. ? 3 : 4;
    }

    std::vector<Label> climb(int origin,const Mouth& start,int seam,double slope) const {
        std::vector<Label> paths(terrain_.size()*bands);
        using Visit=std::pair<float,int>;
        std::priority_queue<Visit,std::vector<Visit>,std::greater<Visit>> queue;
        const int base=origin*bands+band(start.height-terrain_[origin]);
        paths[base]={0.f,float(start.height),-1};
        queue.emplace(0.f,base);
        while (!queue.empty()) {
            const auto [cost,id]=queue.top();
            queue.pop();
            const auto& from=paths[id];
            if (cost!=from.cost) continue;
            const int k=id/bands;
            if (k%nx_==seam) continue;
            const auto p=at(k);
            const auto direction=id==base ? Point(0.) : glm::normalize(p-at(from.previous/bands));
            for (const auto& step:steps_) {
                const int x=k%nx_+step.dx,z=k/nx_+step.dz;
                if (x<0 || z<0 || x>=nx_ || z>=nz_) continue;
                if (seam>=0 && (origin==origin_ ? x>seam : x<seam)) continue;
                const int next=z*nx_+x;
                const double ground=terrain_[next];
                if (next==origin || ground<2.) continue;
                const double dot=glm::dot(direction,step.direction);
                if (dot<-.56) continue;
                if (seam<0 && id==base && glm::dot(axis_,step.direction)*(origin==origin_?1.:-1.)<-.05) continue;
                if (id==base) {
                    const auto leg=glm::dot(start.legs[0],step.direction);
                    if (start.terminal ? leg<.91 :
                        std::abs(leg)>.85 || std::abs(glm::dot(start.legs[1],step.direction))>.85) continue;
                }
                if (std::abs(step.dx)+std::abs(step.dz)==3) {
                    const int off=std::abs(step.dx)==2 ? step.dx/2 : nx_*(step.dz/2);
                    if (terrain_[next-off]<2. || terrain_[k+off]<2.) continue;
                }
                const auto crosses=[&](int before,int after) {
                    const int ax=before%nx_-x,az=before/nx_-z;
                    if (std::abs(ax)>4 || std::abs(az)>4) return false;
                    const int bx=after%nx_-x,bz=after/nx_-z;
                    const int a=step.dx*az-step.dz*ax;
                    const int b=step.dx*bz-step.dz*bx;
                    if (a*b>=0) return false;
                    const int c=ax*bz-az*bx;
                    return c*(c+b-a)<0;
                };
                const auto run=step.run;
                const double up=from.level+slope*run,down=from.level-slope*run;
                if (ground>up+57. || ground<down-119.) continue;
                const double y=glm::clamp(ground+.18,down,up);
                const double turn=1.-dot;
                const auto extend=[&](double level) {
                    const double fill=level-ground;
                    const int to=next*bands+band(fill);
                    auto& target=paths[to];
                    if (cost+run>=target.cost) return;
                    // Price a tall pier at least as heavily as a cut.
                    // Otherwise long, nearly level bridges win the search.
                    const double earth=fill/(fill<0. ? 17. : 15.);
                    const double grade=(level-from.level)/run;
                    const auto price=float(cost+run*(1.+earth*earth+22.*grade*grade)+179.*turn*turn);
                    if (price>=target.cost) return;
                    // Repeated visits to the same horizontal cell must not
                    // manufacture elevation through a spiral over itself.
                    int parent=from.previous;
                    while (parent>=0) {
                        if (parent/bands==next) return;
                        const int earlier=paths[parent].previous;
                        if (earlier>=0 && crosses(parent/bands,earlier/bands)) return;
                        parent=earlier;
                    }
                    target={price,float(level),id};
                    queue.emplace(price,to);
                };
                extend(y);
                if (up-y>3. && up<ground+80. && band(up-ground)!=band(y-ground)) extend(up);
            }
        }
        return paths;
    }
public:
    Survey(Point a,Point b,Point side,double pitch,double left,double right,double margin)
        : start_(a),axis_(glm::normalize(b-a)),side_(side) {
        const double length=glm::distance(a,b);
        const int count=std::max(3,int(std::round(length/pitch)));
        pitch_=length/count;
        const int shift=int(std::ceil(margin/pitch_));
        nx_=count+1+2*shift;
        lo_=int(std::ceil(left/pitch_));
        nz_=lo_+int(std::ceil(right/pitch_))+1;
        origin_=nx_*lo_+shift;
        finish_=origin_+count;
        terrain_.assign(nx_*nz_,0.);
        int i=0;
        for (int z=-2;z<=2;++z) for (int x=-2;x<=2;++x) {
            if (!(std::abs(x)==1 || std::abs(z)==1)) continue;
            const auto d=axis_*double(x)+side_*double(z);
            steps_[i++]={x,z,glm::normalize(d),glm::length(d)*pitch_};
        }
    }

    Point at(int id) const {
        return start_+axis_*((id%nx_-origin_%nx_)*pitch_)+side_*((id/nx_-lo_)*pitch_);
    }

    void block(Point p,double radius) {
        const auto d=(p-start_)/pitch_;
        const auto x=glm::dot(d,axis_)+origin_%nx_,z=glm::dot(d,side_)+lo_;
        const double margin=radius/pitch_;
        if (x<-margin || z<-margin || x>=nx_+margin || z>=nz_+margin) return;
        for (int j=std::max(0,int(z-margin));j<nz_ && j<=z+margin;++j)
            for (int i=std::max(0,int(x-margin));i<nx_ && i<=x+margin;++i)
                if ((i-x)*(i-x)+(j-z)*(j-z)<margin*margin) terrain_[j*nx_+i]=-1.;
    }

    template<class Elevation>
    void sample(Elevation height) {
        // Each sample has one writer. Preserve the original linear order
        // for the subsequent deterministic route search.
        planBatch<768>(terrain_.size(),[&](std::size_t index) {
            const int i=int(index);
            if (terrain_[i]>=0. || i==origin_ || i==finish_) terrain_[i]=height(at(i));
        });
    }

    template<class Evaluate>
    bool solve(const Mouth& a,const Mouth& b,double gain,bool rescue,Evaluate accept) const {
        // Keep the approaches on opposite sides of the target ridge.
        // Otherwise both fronts may choose the same gully for the ascent.
        const int seam=rescue ? -1 : (origin_%nx_+finish_%nx_)/2;
        // A long alpine approach needs enough freedom to leave a
        // confined valley. Keep clearance for final curve smoothing.
        const double slope=gain>=1000. ? .117 : .10;
        const auto policy=terrain_.size()>=1600 ? std::launch::async : std::launch::deferred;
        auto outgoing=std::async(policy,[&] { return climb(origin_,a,seam,slope); });
        const auto to=climb(finish_,b,seam,slope);
        const auto from=outgoing.get();
        std::vector<Join> ranked;
        const double floor=std::max(a.height,b.height);
        for (int k=0;k<int(terrain_.size());++k) {
            if (terrain_[k]<2. || k==origin_ || k==finish_) continue;
            if (!rescue && k%nx_!=seam) continue;
            const auto p=at(k);
            if (!rescue && (k/nx_<=lo_ || terrain_[k]<floor+gain)) continue;
            Join best{1.e10,-1,-1};
            for (int i=k*bands;i<k*bands+bands;++i) {
                if (from[i].previous<0) continue;
                for (int j=k*bands;j<k*bands+bands;++j) {
                    if (to[j].previous<0 || std::abs(from[i].level-to[j].level)>33.f) continue;
                    const auto d=glm::normalize(at(from[i].previous/bands)-p);
                    const auto e=glm::normalize(at(to[j].previous/bands)-p);
                    const auto bend=1.+glm::dot(d,e);
                    if (bend>1.46) continue;
                    const double rise=.5*(from[i].level+to[j].level)-floor;
                    const double cost=from[i].cost+to[j].cost+480.*bend*bend+
                                      34.*std::abs(from[i].level-to[j].level);
                    const double score=rescue ? cost : cost-61.*std::min(rise,1260.)-14.*rise;
                    if (score<best.score) best={score,i,j};
                }
            }
            if (best.a>=0) ranked.push_back(best);
        }
        std::sort(ranked.begin(),ranked.end(),[](auto& x,auto& y){return x.score<y.score;});
        std::vector<Point> tried;
        for (const auto& entry:ranked) {
            const auto p=at(entry.a/bands);
            if (std::any_of(tried.begin(),tried.end(),[&](Point q){return glm::distance(p,q)<pitch_*1.55;})) continue;
            if (tried.size()>=26) break;
            tried.push_back(p);
            std::vector<Traverse> path;
            for (int i=entry.a;i>=0;i=from[i].previous) path.push_back({at(i/bands),from[i].level});
            std::reverse(path.begin(),path.end());
            path.back().height=.5*(from[entry.a].level+to[entry.b].level);
            for (int i=to[entry.b].previous;i>=0;i=to[i].previous) path.push_back({at(i/bands),to[i].level});
            path.front()={a.p,a.height};
            path.back()={b.p,b.height};
            if (accept(path)) return true;
        }
        return false;
    }
};

}
