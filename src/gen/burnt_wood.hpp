#pragma once

#include "damage.hpp"
#include "gen/cinders.hpp"
#include "gen/plants.hpp"
#include "mesh.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gen::cinders {

constexpr float kTurn=2.f*std::numbers::pi_v<float>;

// Broken limbs grow from inside the snag. The first limbs stay fixed
// when the number of segments changes, so the crown does not rotate.
inline void limb(MeshBuilder& m,glm::vec3 root,glm::vec3 end,float r,int sides,glm::vec2 uv) {
    const auto axis=glm::normalize(end-root);
    const auto u=glm::normalize(glm::cross(axis,glm::vec3(0,1,0)));
    const auto v=glm::cross(axis,u);
    auto a=u*r;
    for (int i=1;i<=sides;++i) {
        const float turn=kTurn*i/sides;
        const auto b=i==sides ? u*r : r*(u*std::cos(turn)+v*std::sin(turn));
        const auto x=end+a*.49f,y=end+b*.49f;
        m.surface={Material::Rubber,{.056f,.047f,.04f}};
        m.quad(root+a,root+b,y,x,uv,uv,uv,uv);
        m.surface.tint={.119f,.094f,.08f};
        m.tri(x,y,end+.12f*r*axis,uv,uv,uv);
        a=b;
    }
}

struct Pattern { float angle; unsigned id; };
inline Pattern pattern(const fire::Trunk& tree) {
    Rng roll(rng::hash(0x5ca1d,int(tree.base.x*256),int(tree.base.z*256)));
    const float angle=roll.uniform(0.f,kTurn);
    const auto heat=unsigned(91.f+std::min(67.f,170.f*tree.radius))+roll.below(36);
    return {angle,tag(Kind::Wood,heat,24+roll.below(17))};
}

// The distant mesh uses the usual instance scale for height and the
// three spare tint channels for the clock, intervals and width correction.
constexpr fire::Trunk kPrototype{{0,0,0},.25f,4.f};
inline void instance(Instances& out,const fire::Trunk& t,double charredAt) {
    if (out.groups.empty() || out.groups.back().model!=Model::BurntSnag)
        out.groups.push_back({Model::BurntSnag,std::uint32_t(out.data.size()),0,t.base,t.base,0.f});
    auto& run=out.groups.back();
    const float height=t.height/kPrototype.height,width=t.radius/kPrototype.radius;
    const auto [angle,id]=pattern(t);
    const glm::vec3 data(float(charredAt),float(id&65535u),width/height);
    out.data.push_back({t.base,pattern(kPrototype).angle-angle,data,height});
    ++run.count;
    run.lo=glm::min(run.lo,t.base);
    run.hi=glm::max(run.hi,t.base);
    run.maxScale=std::max({run.maxScale,width,height});
}

inline void snag(MeshBuilder& m,const fire::Trunk& tree,double charredAt,int lod) {
    const auto a=tree.base;
    const float h=tree.height,r=tree.radius;
    if (r<=0.f || h<=0.f) return;
    const auto [angle,id]=pattern(tree);
    m.windowId=id;
    Rng roll(rng::hash(0x41b2,int(a.x*256),int(a.z*256)));
    // The stamped mesh stays resident as the embers cool. A negative
    // second component selects planar UVs for snapped ends and branches.
    const glm::vec2 cut(float(charredAt),-1.f);
    const glm::vec3 up(0,1,0);
    const float split=std::min(h*.23f,r*2.f);
    const auto heart=a+up*(h-split*.86f);
    const int sides=lod ? 10 : 20;
    struct Rib { glm::vec3 foot,shoulder,rim,inner; glm::vec2 uv; float tint; };
    const auto rib=[&](int i) {
        // Both shared meshes sample the same radial pattern.
        const int sector=i*(20/sides);
        Rng grain(rng::hash(0x5a17,int(a.x*256),int(a.z*256),sector));
        const float turn=angle+kTurn*sector/20;
        const auto radial=glm::vec3(std::cos(turn),0,std::sin(turn))*r;
        const float width=grain.uniform(.84f,1.08f);
        const float buttress=lod ? 1.15f : sector%4==0 ? grain.uniform(1.95f,2.52f) : 1.23f;
        const float top=h+split*grain.uniform(-.45f,.34f);
        const float rise=std::min(h*.23f,r*grain.uniform(2.f,3.6f));
        return Rib{a+radial*buttress-up*std::max(.23f,r*1.7f),
                   a+radial*width+up*rise,
                   a+radial*(width*.77f)+up*top,
                   a+radial*.37f+up*(top-split*.25f),
                   {cut.x,kTurn*r*i/sides},grain.uniform(.53f,1.32f)};
    };
    const auto first=rib(0);
    auto x=first;
    for (int i=1;i<=sides;++i) {
        auto y=i==sides ? first : rib(i);
        y.uv.y=kTurn*r*i/sides;
        m.surface={Material::Rubber,glm::vec3(.063f,.054f,.046f)*x.tint};
        if (!lod) {
            m.quad(x.foot,x.shoulder,y.shoulder,y.foot,x.uv,x.uv,y.uv,y.uv);
            m.quad(x.shoulder,x.rim,y.rim,y.shoulder,x.uv,x.uv,y.uv,y.uv);
        } else m.quad(x.foot,x.rim,y.rim,y.foot,x.uv,x.uv,y.uv,y.uv);
        if (lod==0) {
            m.surface.tint=glm::vec3(.127f,.101f,.081f)*x.tint;
            m.quad(x.rim,x.inner,y.inner,y.rim,cut,cut,cut,cut);
            m.surface.tint={.03f,.022f,.016f};
            m.tri(x.inner,heart,y.inner,cut,cut,cut);
        } else m.tri(x.rim,heart,y.rim,cut,cut,cut);
        x=y;
    }
    const int count=lod ? 2 : 5;
    for (int i=0;i<count;++i) {
        const float turn=angle+2.4f*i+roll.uniform(-.23f,.23f);
        const auto outward=glm::vec3(std::cos(turn),0,std::sin(turn));
        const auto start=a+up*h*(.8f-.085f*i);
        const float reach=std::max(1.8f*r,h*roll.uniform(.12f,.25f));
        const auto end=start+outward*reach+up*h*roll.uniform(.09f,.29f);
        limb(m,start,end,r*roll.uniform(.22f,.33f),lod ? 3 : 4,cut);
    }
}

}
