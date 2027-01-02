#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace town {

// Round only the interior of a surveyed route. Each end stays at its
// junction, and adjacent bends share a short straight tangent.
inline void roundCountryBends(std::vector<glm::dvec2>& line) {
    std::vector<glm::dvec2> out;
    for (std::size_t i=1;i+1<line.size();++i) {
        const auto p=line[i],a=p-line[i-1],b=line[i+1]-p;
        const double aa=glm::dot(a,a),bb=glm::dot(b,b),ab=glm::dot(a,b);
        // Keep already smooth curves and very short junction approaches.
        if (std::min(aa,bb)<16. || (ab>0. && ab*ab>.99*aa*bb)) {
            if (!out.empty()) out.push_back(p);
            continue;
        }
        const double left=std::sqrt(aa),right=std::sqrt(bb);
        const double trim=std::min(36.,.42*std::min(left,right));
        const auto u=p-a*(trim/left),v=p+b*(trim/right);
        const double turn=std::acos(glm::clamp(ab/(left*right),-1.,1.));
        const int steps=std::clamp(int(std::ceil(turn/.087)),2,int(trim*1.6));
        if (out.empty()) out.insert(out.end(),line.begin(),line.begin()+i);
        for (int j=0;j<=steps;++j) {
            const double t=double(j)/steps;
            out.push_back(glm::mix(glm::mix(u,p,t),glm::mix(p,v,t),t));
        }
    }
    if (out.empty()) return;
    out.push_back(line.back());
    line.swap(out);
}

// Two links that happen to be surveyed in different tiles can still be
// one continuous bend. Keep the shared point for navigation and meet the
// existing centreline tangentially a short distance down each link.
template<class Clear>
void easeApproach(std::vector<glm::dvec2>& line,bool end,glm::dvec2 tangent,Clear clear) {
    if (line.size()<2) return;
    if (end) std::reverse(line.begin(),line.end());
    const auto p=line.front();
    const double limit=std::min(68.,.32*glm::distance(p,line.back()));
    for (double range:{limit,.65*limit}) {
        if (range<22.) break;
        std::size_t k=1;
        while (k+1<line.size() && glm::distance(p,line[k])<range) ++k;
        const auto dir=glm::normalize(line[k]-line[k-1]);
        auto target=line[k];
        if (glm::distance(p,target)>range+6.) {
            target=line[k-1]+dir*(range-glm::distance(p,line[k-1]));
            --k;
        }
        const double dist=glm::distance(p,target);
        if (dist<20. || glm::dot(tangent,target-p)<.1*dist) continue;
        const auto u=p+.41*dist*tangent,v=target-.31*dist*dir;
        const int steps=std::max(16,int(std::ceil(dist/1.8)));
        std::vector<glm::dvec2> arc{p};
        for (int j=1;j<steps;++j) {
            const double t=double(j)/steps,r=1.-t;
            arc.push_back(p*(r*r*r)+u*(3.*r*r*t)+v*(3.*r*t*t)+target*(t*t*t));
        }
        arc.push_back(target);
        if (!clear(arc)) continue;
        arc.insert(arc.end(),line.begin()+k+1,line.end());
        line.swap(arc);
        break;
    }
    if (end) std::reverse(line.begin(),line.end());
}

}
