#pragma once

#include "gen/fence.hpp"
#include "gen/plant_parts.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen::hedges {

enum class Kind { Box, Privet, Copper, Laurel, Hawthorn, Cedar };

struct Form {
    Kind kind;
    float width, front, rear, bevel, sway;
    glm::vec3 base, tips;

    float height(bool street, float sample) const {
        return (street ? front : rear)*sample;
    }
};

// One species and pruning regime per garden, across the gate, around
// corners and in the two mesh LODs. A hedge is still a normal fence run.
inline Form form(std::uint64_t seed) {
    constexpr std::array<Form,6> styles{{
        {Kind::Box,     .46f,.58f,1.10f,.12f,.025f,{.88f,1.06f,.58f},{1.18f,1.31f,.68f}},
        {Kind::Privet,  .67f,.99f,1.87f,.21f,.065f,{.68f,.95f,.71f},{.79f,1.12f,.62f}},
        {Kind::Copper,  .81f,1.22f,1.73f,.47f,.11f,{1.44f,.56f,.62f},{1.92f,.42f,.44f}},
        {Kind::Laurel,  .92f,1.47f,2.25f,.76f,.15f,{.49f,.80f,.76f},{.69f,1.12f,.71f}},
        {Kind::Hawthorn,1.12f,1.14f,1.68f,.81f,.24f,{.95f,1.02f,.58f},{1.04f,1.32f,.79f}},
        {Kind::Cedar,   .86f,1.63f,2.74f,.95f,.21f,{.56f,.77f,.79f},{.54f,.85f,.86f}},
    }};
    Rng r(rng::hash(seed,0xED6E));
    auto style=styles[r.below(styles.size())];
    style.width*=r.uniform(.88f,1.10f);
    return style;
}

inline void sizeForGarden(FenceSpec& s,bool front) {
    // The existing yard generator supplies one random height per run.
    // Reuse it to preserve the layout of neighbouring gates and fences.
    const float relative=front ? s.height/1.1f : s.height/1.85f;
    s.height=form(s.seed).height(front,relative);
}

// Choose once for the field, so every streamed portion and both sides
// of the tractor gate have the same age and dominant species.
inline void fieldBoundary(FenceSpec& s,std::uint64_t field) {
    if (s.style!=FenceStyle::PostRail) return;
    Rng r(rng::hash(field,0xF035));
    if (!r.chance(.26f)) return;
    const auto seed=r.next();
    const auto style=form(seed);
    s.style=FenceStyle::Hedge;
    s.seed=seed;
    s.height=glm::mix(style.front,style.rear,r.uniform(.22f,.81f));
    s.color=glm::vec3(.85f,1.f,.88f)*r.uniform(.82f,1.08f);
    s.lean=s.missing=0.f;
}

inline void draw(MeshBuilder& m,const Frame& f,float length,float h,const FenceSpec& s,
                 const Form& style,int panel,int lod) {
    Rng r(rng::hash(s.seed,panel,0xE747));
    const bool conifer=style.kind==Kind::Cedar;
    const bool flowering=style.kind==Kind::Hawthorn;
    const bool sheared=style.kind==Kind::Box || style.kind==Kind::Privet;
    const auto w=style.width*.5f;
    const float crown=std::min(.6f*h,conifer ? .54f*h : style.bevel*w);
    const float top=w*(1.f-style.bevel), peak=h+style.sway*r.uniform(.02f,.23f);
    const float shoulder=conifer ? .91f*w : w;
    const glm::vec2 profile[]={{-.32f,w},{h-crown,shoulder},{h,top},{peak,0.f},
                               {h,-top},{h-crown,-shoulder},{-.32f,-w}};
    const auto tint=s.color*style.base*r.uniform(.93f,1.07f);
    const auto point=[&](int i,float x) {return f.at(x,profile[i].x,profile[i].y);};
    for (int i=0;i<6;++i) {
        const float u=-.035f,v=length+.035f;
        m.surface={Material::Hedge,tint*(i==0 || i==5 ? .87f : 1.15f)};
        const auto scale=2.f*glm::length(profile[i]-profile[i+1]);
        m.quad(point(i,u),point(i,v),point(i+1,v),point(i+1,u),{0,0},{2*length,0},{2*length,scale},{0,scale});
        for (int end:{0,1}) {
            const float x=end ? v : u;
            const auto uv=[&](int j){return 2.f*glm::vec2(profile[j].y,profile[j].x);};
            m.tri(f.at(x,-.32f,0),point(i+end,x),point(i+1-end,x),{0,-.64f},uv(i+end),uv(i+1-end));
        }
    }

    // Privet and box have planar tops. The other species break up the
    // silhouette with distinct rounded, spreading or upright crowns.
    if (!sheared) {
        const int bushes=std::max(1,int(std::round(length/(conifer ? .69f : .89f))));
        for (int j=0;j<bushes;++j) {
            const float x=length*(j+r.uniform(.4f,.6f))/bushes;
            const float radius=conifer ? .38f*h : std::min(h*.38f,w*.92f);
            const auto c=f.at(x,h-radius*.79f+style.sway*r.uniform(-.51f,.72f),r.uniform(-.19f,.19f)*w);
            const glm::vec3 radii(std::min(.58f,length*.54f/bushes),radius,w*(flowering ? 1.16f : 1.f));
            const auto shade=style.tips*s.color*r.uniform(.81f,1.12f);
            plant::shell(m.vertices(),c,radii,0,flowering ? .34f : .18f,r,f.at(x,h*.32f,0),
                         {Material::Leaves,shade,conifer ? plant::kNeedleShell : plant::kLeafShell});
        }
    }
    if (lod) return;

    const int shoots=std::max(2,int(std::ceil(length*(sheared ? 2.f : 2.5f))));
    for (int j=0;j<shoots;++j) {
        const float x=length*(j+r.uniform(.24f,.76f))/shoots;
        const float side=j%2 ? 1.f : -1.f;
        const bool tip=j%3==0;
        const float y=tip ? h+style.sway*r.uniform(-.45f,.32f) : (h-.48f*crown)*r.uniform(.48f,.98f);
        const auto c=f.at(x,y,side*(tip ? .52f*top : .95f*w));
        const auto shade=s.color*style.tips*(.58f+.54f*y/h);
        const float span=sheared ? .23f : .44f;
        const auto centre=f.at(x,h*.39f,0);
        plant::leafCards(m.vertices(),c,{.2f,span*.19f,.057f},2,span,r,centre,
                         {Material::Leaves,shade,conifer ? plant::kNeedles :
                            style.kind==Kind::Laurel ? plant::kBroadleaf : plant::kSmallLeaves});
        if (flowering && r.chance(.69f)) {
            const auto blossom=(s.seed&8) ? glm::vec3(1.f,.68f,.72f) : glm::vec3(.97f,.92f,.76f);
            plant::leafCards(m.vertices(),c,{.12f,.08f,.15f},3,.24f,r,centre,{Material::Leaves,blossom,plant::kFlowers});
        }
    }
}

} // namespace gen::hedges
