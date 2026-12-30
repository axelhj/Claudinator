#pragma once

#include "gen/commercial_detail.hpp"
#include "gen/mediterranean.hpp"
#include "gen/parcel_alley.hpp"

namespace gen::parcel {

// Dress the point of a wedge or the two ends of a chamfer. Each stone
// has a common mitre on the angle bisector, including a very acute tip.
// The returns leave both the first pane and the awning clear.
inline void quoin(MeshBuilder& m,const Ring& r,int joint,float extent,float depth,
                  float low,float high,Surface stone,int lod) {
    const auto normal=parcel::normal;
    const auto a=r[joint],b=r[joint ? joint-1 : r.count-1],c=r.next(joint);
    const auto u=glm::normalize(a-b),v=glm::normalize(c-a);
    const auto left=normal(u),right=normal(v);
    const auto mitre=(left+right)/(1.f+glm::dot(left,right));
    // Scale all courses together so the sharpest nose returns no
    // further than a third of a metre and the plinth remains proud.
    depth*=std::min(1.f,1.3f/glm::length(mitre));
    const auto tip=a+mitre*depth;
    const auto p=a-u*extent,q=a+v*extent;
    const auto l=p+left*depth,h=q+right*depth;
    m.surface=stone;
    if (lod) {
        const auto side=[&](glm::vec2 s,glm::vec2 t) {
            const float size=glm::length(t-s);
            m.quad(at(s,low),at(t,low),at(t,high),at(s,high),
                   {0,low},{size,low},{size,high},{0,high});
        };
        side(l,tip);
        side(tip,h);
        return;
    }
    const auto inside=a-mitre*.012f;
    const std::array<glm::vec2,4> before{l,tip,inside,p-left*.012f};
    const std::array<glm::vec2,4> after{tip,h,q-right*.012f,inside};
    prism(m,before,4,low,high);
    prism(m,after,4,low,high);
}

inline void corner(MeshBuilder& m,const Walls& sides,const OfficeParams& p,int lod) {
    using town::Profile;
    const auto g=p.outline;
    if (lod>=2 || g.paired() || !g.angular() || g.shape==Profile::Court) return;
    const auto& s=p.facade;
    const float h=s.groundHeight,top=facadeHeight(s);
    const auto r=g.ring(p.box.min,p.box.max);
    const auto stone=commercial::dressStone(s);
    const auto weathered=Surface{stone.material,stone.tint*.693f};
    const auto style=rng::hash(p.seed,0xB011)%4;
    const bool pointed=g.shape==Profile::Triangle;
    const bool cut=g.frontCut();
    int joint=pointed ? 2 : g.shape==Profile::Skew ? (g.tilt<16 ? 2 : 3) :
              cut ? (g.tilt<16 ? 2 : 4) : g.tilt<16 ? 2 : r.count-1;
    const auto left=joint-1,right=joint;
    const float width=pointed ? .74f : .567f;
    quoin(m,r,joint,width,.119f,.023f,h-.177f,weathered,lod);
    quoin(m,r,joint,width*.78f,.102f,h+.094f,top-.226f,stone,lod);
    if (!lod) {
        const int stones=std::max(6,int((h-.367f)/.46f));
        const float row=(h-.367f)/stones;
        for (int i=0;i<stones;++i) {
            const float y=.051f+i*row;
            quoin(m,r,joint,width*(i%2 ? 1.f : .817f),.156f,y,y+row-.026f,
                   i%3 ? stone : Surface{stone.material,stone.tint*.885f},0);
        }
        quoin(m,r,joint,width+.089f,.222f,.024f,.291f,weathered,0);
        for (int i=1;i<s.floors;++i) {
            const float y=h+(i-1)*s.floorHeight;
            quoin(m,r,joint,width*.864f,.216f,y-.149f,y+.048f,weathered,0);
        }
    }
    const auto run=[&](int side,bool first) {
        const auto& [f,w]=sides[side];
        m.surface=stone;
        m.block(f,{{0,h-.136f},{w,h+.071f}},0,.184f,lod ? kFront : kNoBack);
        m.surface=weathered;
        m.block(f,{{0,h+.075f},{w,h+.139f}},0,.112f,lod ? kFront : kNoBack);
        if (s.frenchBalconies || w<4.2f) return;
        const float edge=std::min(s.corner,w*.25f);
        const auto bays=repeatAlong(w-2.f*edge,s.bay);
        const int bay=first ? 0 : bays.count-1;
        const auto centre=edge+bays.centre(bay);
        const float radius=std::min(bays.step*.396f,1.052f);
        if (radius<.52f) return;
        const int increment=style==3 ? 1 : style==1 ? 3 : 2;
        for (int i=1;i<std::min(5,s.floors);i+=increment) {
            const float y=h+(i-1)*s.floorHeight+.294f;
            juliet(m,f,{{centre-radius,y},{centre+radius,y+2.35f}},p.seed,
                   rng::hash(p.seed,i,side,0x610D),lod);
        }
    };
    run(left,false);
    run(right,true);
}

} // namespace gen::parcel
