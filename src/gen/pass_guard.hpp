#pragma once
#include "gen/road_parts.hpp"
#include "mountain_grade.hpp"

namespace gen::roadparts {

// Sections use the paved edge at each road vertex. Both cells therefore
// produce the same end section, even when only one owns the reflector.
struct PassEdge {
    glm::dvec2 p,n;
    double y,rise;

    glm::vec3 at(const Ctx& c,double out,double up) const {
        return c.local(p+n*out,y+up);
    }

    // Two-sided boards point into the curve for traffic in either
    // direction. The cantilever keeps them outside the swept width.
    void bendBoard(Ctx& c,glm::vec3 across,glm::vec3 along) const {
        const auto up=glm::vec3(0.f,1.f,0.f);
        const auto mast=at(c,.215,.05)-along*.048f-across*.048f;
        c.m.surface={Material::Aluminum,{.38f,.4f,.42f}};
        c.m.beam(mast,mast+up*1.35f,along*.096f,across*.096f);
        c.m.beam(mast+up*1.25f,mast+up*1.25f+across*.54f,along*.096f,up*.1f);
        c.m.surface={Material::TrimPaint,{1.f,.72f,.08f}};
        const auto base=at(c,.2,1.4)-along*.038f;
        c.m.beam(base,base+across*.88f,along*.076f,up*.88f);
        c.m.surface={Material::TrimPaint,{.055f,.058f,.067f}};
        for (float dir:{-1.f,1.f}) {
            const auto corner=base+along*(.038f+dir*.046f);
            const auto pt=[&](float x,float y) { return corner+across*x+up*y; };
            for (float y:{.055f,.825f}) {
                c.quad(pt(.085f,.44f),pt(.457f,y),pt(.792f,y),pt(.42f,.44f),
                       {0,0},{1,0},{1,1},{0,1},along*dir);
            }
        }
    }

    void post(Ctx& c,bool marker,bool sharp) const {
        if (!c.markings || c.lod>1 || !c.owns(p) || rise<.95) return;
        const auto across=glm::vec3(n.x,0.f,n.y);
        const auto along=glm::vec3(n.y,0.f,-n.x);
        const auto part=[&](double z,double h,float width,float depth,Surface material) {
            const auto corner=at(c,.215,z)-.5f*(along*width+across*depth);
            c.m.surface=material;
            c.m.beam(corner,corner+glm::vec3(0.f,h,0.f),along*width,across*depth);
        };
        if (sharp) {
            bendBoard(c,across,along);
        } else if (marker && !c.lod) {
            part(.05,1.14,.135f,.105f,{Material::TrimPaint,{.93f,.92f,.86f}});
            part(.89,.22,.141f,.112f,{Material::TrimPaint,{.056f,.062f,.068f}});
            part(.955,.087,.148f,.115f,{Material::Aluminum,{1.f,.55f,.08f}});
        } else part(.05,.695,.105f,.088f,{Material::Aluminum,{.38f,.4f,.42f}});
    }
};

inline void guardRail(Ctx& c,const PassEdge& a,const PassEdge& b) {
    if (!c.owns((a.p+b.p)*.5)) return;
    const auto normal=glm::normalize(a.n+b.n);
    const auto face=[&](double x,double y,double u,double v,double side,double up,bool taper) {
        const auto at=[&](const PassEdge& section,double d,double h) {
            return section.at(c,d,taper ? .09+(h-.09)*section.rise : h);
        };
        c.quad(at(a,x,y),at(b,x,y),at(b,u,v),at(a,u,v),
               {0,0},{1,0},{1,1},{0,1},{normal.x*side,up,normal.y*side});
    };
    if (c.lod<2) {
        c.m.surface={Material::Concrete,{.66f,.66f,.62f}};
        face(-.054,-.14,-.054,.064,-1.,0.,false);
        face(-.054,.064,.30,.064,0.,1.,false);
        face(.30,.064,.30,-.24,1.,0.,false);
    }
    c.m.surface={Material::Aluminum,{.66f,.69f,.70f}};
    if (!c.lod && c.markings) {
        // Corrugated galvanized beam. The collision mesh keeps a smooth
        // inside face so a bike running along it cannot snag on a rib.
        face(.12,.43,.037,.51,-1.,0.,true);
        face(.037,.51,.117,.615,-1.,0.,true);
        face(.117,.615,.037,.72,-1.,0.,true);
        face(.037,.72,.12,.805,-1.,0.,true);
    } else face(.037,c.markings ? .43 : .056,.037,.805,-1.,0.,true);
    const double inside=(!c.lod && c.markings) ? .12 : .037;
    if (c.lod<2) face(inside,.805,.17,.805,0.,1.,true);
    face(.17,.805,.17,.43,1.,0.,true);
}

inline void passGuards(Ctx& c,const Near& near) {
    const auto lo=c.origin-14.,hi=c.origin+grid::kCellSize+14.;
    for (const auto* road:near.roads) {
        if (!town::mountainRoad(*road)) continue;
        // Test a side-road opening against the neighbouring roads only.
        // The current arc is already known to be clear of bridge decks,
        // so avoid projecting every fence panel onto the whole pass.
        Near other;
        other.net=near.net;
        for (auto r:near.roads) if (r!=road) other.roads.push_back(r);
        other.bulbs=near.bulbs;
        const auto& line=road->pts;
        double arc=0.;
        for (std::size_t i=0;i+1<line.size();++i) {
            const auto a=line[i],b=line[i+1];
            const double start=arc,len=glm::distance(a,b);
            arc+=len;
            if (len<1. || glm::any(glm::lessThan(glm::max(a,b),lo)) ||
                glm::any(glm::greaterThan(glm::min(a,b),hi))) continue;
            if (near.deckOf(road,start+.001,arc-.001)) continue;
            const auto axis=(b-a)/len;
            const auto sections=roadSides(*road,i,len);
            const double half=road->width*.5;
            const double lift=liftOf(road->kind)+town::kLayerLift*road->layer;
            for (double sign:{-1.,1.}) {
                const auto exposed=[&](double t) {
                    const auto p=a+axis*t;
                    if (glm::distance(p,line.front())<44. || glm::distance(p,line.back())<44.) return false;
                    const double s=start+t;
                    if (near.deckOf(road,s-15.,s+15.)) return true;
                    const auto side=glm::normalize(sections.at(t))*sign;
                    const double y=road->gradeAt(s);
                    return y-c.island.groundBeforeRoadCuts(p+side*(half+2.))>1.3 ||
                           y-c.island.groundBeforeRoadCuts(p+side*(half+9.))>3.1;
                };
                const bool first=exposed(0.),last=exposed(len);
                if (!first && !last) continue;
                const auto edge=[&](double t) {
                    const auto n=sections.at(t)*sign;
                    const double taper=std::min(first ? 1. : t/4.,last ? 1. : (len-t)/4.);
                    const double u=std::floor(t/kRoadPiece)*kRoadPiece,v=std::min(len,u+kRoadPiece);
                    const double y=glm::mix(road->gradeAt(start+u),road->gradeAt(start+v),v>u ? (t-u)/(v-u) : 0.);
                    return PassEdge{a+axis*t+n*half,glm::normalize(n),y+lift,
                                    .17+.83*std::clamp(taper,0.,1.)};
                };
                for (double t=0.;t<len-.001;t+=4.) {
                    const double d=std::min(t+4.,len);
                    const auto from=edge(t),to=edge(d);
                    if (glm::distance(from.p,to.p)<.025) continue;
                    if (other.blocked((from.p+to.p)*.5,nullptr,3.8)) continue;
                    guardRail(c,from,to);
                    if (d-t<=1. || !c.markings) continue;
                    const bool marker=std::floor((start+t)/24.)!=std::floor((start+d)/24.);
                    bool sharp=false;
                    if (marker && c.lod<2) {
                        // Look along both adjoining chords. Only the outside
                        // rail on a substantial turn needs alignment arrows.
                        const auto p=a+axis*t;
                        auto lo=i,hi=i+1;
                        while (lo && glm::distance(line[lo],p)<30.) --lo;
                        while (hi+1<line.size() && glm::distance(line[hi],p)<30.) ++hi;
                        const auto turn=glm::normalize(line[hi]-p)-glm::normalize(p-line[lo]);
                        sharp=glm::dot(turn,from.n)<-.235;
                    }
                    from.post(c,marker,sharp);
                }
            }
        }
    }
}

}
