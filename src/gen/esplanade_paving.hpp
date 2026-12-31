#pragma once

#include "gen/esplanade.hpp"
#include "gen/road_parts.hpp"

namespace gen::avenue {
namespace {
using namespace town::esplanade;

// Use the road strip's surveyed heights so paving, turf and kerbs drape
// over the same crossfall on both the collision and the visible meshes.
struct Paving {
    roadparts::Ctx& c;
    const Block& block;
    double start,end;
    const std::vector<double>& offsets;
    const std::vector<double>& h0;
    const std::vector<double>& h1;

    glm::vec3 at(double t,double d,double lift) const {
        const auto next=std::upper_bound(offsets.begin(),offsets.end(),d);
        const int hi=std::clamp(int(next-offsets.begin()),1,int(offsets.size())-1);
        const int lo=hi-1;
        const double f=(d-offsets[lo])/(offsets[hi]-offsets[lo]);
        const double h=glm::mix(glm::mix(h0[lo],h0[hi],f),glm::mix(h1[lo],h1[hi],f),(t-start)/(end-start));
        return c.local(block.at(t,d),h+lift);
    }

    void top(double from,double to,double d0,double d1,bool grass) const {
        const double a=std::max(start,from),b=std::min(end,to);
        if (b-a<1.e-5) return;
        c.m.surface=grass ? Surface{Material::Ground,{.73f,1.08f,.83f}} :
            Surface{Material::Paving,{1.14f,1.04f,.91f}};
        const auto uv=[&](double t,double d) { return grass ? glm::vec2{} : glm::vec2(d+walk,t); };
        const auto p=[&](double t,double d){return at(t,d,kKerbHeight);};
        for (auto u:offsets) {
            if (u<=d0 || u>d1) continue;
            c.quad(p(a,d0),p(a,u),p(b,u),p(b,d0),uv(a,d0),uv(a,u),uv(b,u),uv(b,d0),{0,1,0});
            d0=u;
        }
    }

    void wall(Point a,Point b,Point facing) const {
        if (c.lod>=2) return;
        c.m.surface=roadparts::kKerb;
        const auto low=[&](Point p){return at(p.x,p.y,-.038);};
        const auto high=[&](Point p){return at(p.x,p.y,kKerbHeight);};
        const float span=float(glm::distance(a,b));
        c.quad(low(a),low(b),high(b),high(a),{0,0},{span,0},{span,1},{0,1},
               {float(facing.x),0,float(facing.y)});
    }
    void kerb(double from,double to,double d,double sign) const {
        const double a=std::max(start,from),b=std::min(end,to);
        if (b-a>1.e-5) wall({a,d},{b,d},block.right*sign);
    }
    void cap(double t,double lo,double hi,double sign) const {
        if (t<start || t>=end) return;
        for (auto d:offsets) if (d>lo && d<=hi) {
            wall({t,lo},{t,d},block.forward*sign);
            lo=d;
        }
    }

    // Clip each paint stroke to this section even when it runs diagonally
    // through several sections or across the edge of a cell.
    void stroke(Point a,Point b,double width) const {
        if (!c.markings || c.lod || std::min(a.x,b.x)-width>end || std::max(a.x,b.x)+width<start) return;
        const auto d=glm::normalize(b-a);
        const auto off=.5*width*Point(-d.y,d.x);
        std::array<Point,8> v{a-off,a+off,b+off,b-off},next{};
        int n=4;
        for (int k:{0,1}) {
            if (!n) return;
            int count=0;
            const double bound=k ? end : start;
            auto p=v[n-1];
            for (int i=0;i<n;++i) {
                const auto q=v[i];
                if ((p.x<bound)!=(q.x<bound)) next[count++]=glm::mix(p,q,(bound-p.x)/(q.x-p.x));
                if ((q.x<bound)==bool(k)) next[count++]=q;
                p=q;
            }
            n=count;
            v=next;
        }
        c.m.surface=roadparts::kWhite;
        const auto paint=[&](Point p){return at(p.x,p.y,.03);};
        for (int i=2;i<n;++i) {
            const auto u=paint(v[0]),p=paint(v[i-1]),q=paint(v[i]);
            const float winding=glm::cross(p-u,q-u).y;
            if (std::abs(winding)>1.e-6f)
                c.m.tri(u,winding>0 ? p : q,winding>0 ? q : p,{0,0},{1,0},{1,1});
        }
    }

    void parkRow(Row row,int side) const {
        // A garden has small paved seating bays facing the walk. Parallel
        // bays need less depth than angled cars, leaving a wider lawn.
        const double edge=row.parking() ? row.edge() : benchEdge;
        const double lawn=row.curb ? hedge : edge;
        const double inner=side>0 ? walk : -lawn,outer=side>0 ? lawn : -walk;
        double t=0.;
        if (!row.parking()) for (int i=0;i<row.groups();++i) {
            const double seat=row.seat(i,side);
            top(t,seat-benchHalf,inner,outer,true);
            top(seat-benchHalf,seat+benchHalf,inner,outer,false);
            t=seat+benchHalf;
        }
        top(t,row.length,inner,outer,true);
        cap(0.,inner,outer,-1.);
        cap(row.length,inner,outer,1.);
        if (row.curb) {
            kerb(0.,row.length,side*hedge,side);
            if (edge<width*.5) {
                // In the parallel layout retain a planted buffer against
                // the existing sidewalk for the unused depth of the bay.
                const auto a=side>0 ? edge : -width*.5,b=side>0 ? width*.5 : -edge;
                top(0.,row.length,a,b,true);
                cap(0.,a,b,-1.);
                cap(row.length,a,b,1.);
            }
        }
        const auto [lo,hi]=std::minmax({side*edge,side*row.entry()});
        const int facing=row.curb ? -side : side;
        const auto bed=[&](double a,double b) {
            top(a,b,lo,hi,true);
            kerb(a,b,row.entry()*side,facing);
            cap(a,lo,hi,-1.);
            cap(b,lo,hi,1.);
        };
        if (!row.parking()) { bed(0.,row.length); return; }
        t=0.;
        for (int i=0;i<row.groups();++i) {
            const double a=row.start(i),b=row.end(i);
            bed(t,a);
            if (edge<width*.5) kerb(a,b,side*edge,facing);
            t=b;
            if (c.lod || !c.markings || b<start || a>end) continue;
            const auto stalls=row.stalls(i);
            const bool parallel=row.style==Style::Parallel;
            const double span=parallel ? 1.42 : 2.57*std::sin(row.angle());
            const double inside=stalls.depth+(row.curb ? span : -span);
            const double outside=2.*stalls.depth-inside;
            const double shift=parallel ? 0. : side*2.57*std::cos(row.angle());
            for (int j=0;j<=stalls.count;++j) {
                const double centre=stalls.at(j)-.5*stalls.pitch;
                const auto point=[&](double sign) {
                    // Clip the end lines against tree islands without
                    // turning them across the corners of parked cars.
                    const auto t=std::clamp(centre+sign*shift,a+.12,b-.12);
                    const auto fraction=std::abs(shift)>.001 ? (t-centre)/shift : sign;
                    return Point(t,side*(stalls.depth+fraction*(inside-stalls.depth)));
                };
                stroke(point(1.),point(-1.),.11);
            }
            if (parallel) stroke({a,side*outside},{b,side*outside},.11);
        }
        bed(t,row.length);
    }
    void promenade() const {
        const double length=block.length;
        top(0.,length,-walk,walk,false);
        for (int s:{1,-1}) parkRow(block.row(s),s);
        cap(0.,-walk,walk,-1.);
        cap(length,-walk,walk,1.);
        if (c.lod || !c.markings) return;
        for (const double t:{-1.6,length+1.6}) {
            if (t-1.4>end || t+1.4<start) continue;
            for (int i=-11;i<=11;++i) stroke({t-1.22,i*1.08},{t+1.22,i*1.08},.54);
        }
    }
};
}

void section(roadparts::Ctx& c,const Block& block,double t0,double t1,
             const std::vector<double>& offsets,const std::vector<double>& a,const std::vector<double>& b) {
    if (!block.active() || !c.promenades || t1<setback-3. || t0>block.length+setback+3.) return;
    roadparts::Ctx bed{c.island,c.cell,c.origin,c.lod,MeshBuilder(*c.promenades)};
    bed.markings=c.markings;
    Paving{bed,block,t0-setback,t1-setback,offsets,a,b}.promenade();
}
}
