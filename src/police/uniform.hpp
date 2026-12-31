#pragma once

#include "anim/human_mesh.hpp"
#include "anim/skin_builder.hpp"
#include "gen/service_letters.hpp"
#include "rng.hpp"

namespace police {

constexpr glm::vec3 kTrim{.88f,.71f,.27f},kPatrolBlue{.041f,.113f,.229f};

inline anim::Look uniform(std::uint64_t seed,int role) {
    auto l=anim::randomLook(rng::hash(seed,0xC053,role),role==1 ? anim::Sex::Female : anim::Sex::Male);
    const bool armored=role==3;
    l.build.height=1.82f;
    l.build.girth=1.f;
    l.hair=role==1 ? anim::Hair::Bun : anim::Hair::Buzz;
    l.beard=false;
    l.hat=role<2 ? anim::Hat::Cap : anim::Hat::None;
    l.hatColor={.022f,.041f,.078f};
    l.top=role>=2 ? anim::Top::TrackJacket : anim::Top::Polo;
    l.topColor=armored ? glm::vec3(.039f,.051f,.069f) : kPatrolBlue;
    l.accent=armored ? glm::vec3(.1f,.12f,.14f) : kTrim;
    l.bottom=anim::Bottom::Chinos;
    l.bottomColor={.022f,.037f,.06f};
    l.shoes=anim::Shoes::Boots;
    l.shoeColor={.021f,.02f,.022f};
    return l;
}

inline void equipment(std::vector<anim::SkinVertex>& out,int role,bool close) {
    using namespace anim;
    using glm::vec3;
    const auto chest=bind(bone::Chest),head=bind(bone::Head),hips=bind(bone::Hips);
    const bool tactical=role==3;
    const Paint webbing{{.018f,.024f,.033f},Material::Cloth},panel{{.042f,.065f,.094f},Material::Cloth};
    const Paint steel{{.214f,.258f,.318f},Material::TrimPaint},badge{kTrim,Material::TrimPaint};
    const Paint reflector{{.78f,.84f,.87f},Material::TrimPaint};
    SkinBuilder b(out);
    const auto box=[&](vec3 at,vec3 half,Paint paint,Bind joint) {
        b.box(at,half,glm::mat3(1),paint,joint);
    };
    b.tube({{{0,.96f,0},.166f,.123f,hips},{{0,1.02f,0},.167f,.123f,hips}},
           {1,0,0},{0,0,1},16,[&](vec3,float){return webbing;},true,true,3.f);
    box({0,.99f,-.125f},{.042f,.024f,.005f},steel,hips);
    for (float s:{-1.f,1.f}) {
        box({.155f*s,.971f,-.037f},{.036f,.056f,.049f},webbing,hips);
        box({.155f*s,1.009f,-.037f},{.039f,.016f,.051f},panel,hips);
    }
    b.tube({{{0,1.095f,0},.166f,.123f,bind(bone::Spine)},
            {{0,1.16f,0},.176f,.135f,bind(bone::Spine)},
            {{0,1.345f,-.007f},.189f,.137f,chest},
            {{0,1.44f,0},.172f,.116f,chest}},
           {1,0,0},{0,0,1},close ? 24 : 12,[&](vec3,float){return tactical ? webbing : panel;},true,true,3.3f);
    box({0,1.344f,.13f},{.133f,.043f,.009f},webbing,chest);
    if (tactical && close) {
        const auto mark=[&](float x,float y) {
            return SkinVertex{{x,1.344f+y,.14f},{0,0,1},{x,y},reflector.color,
                              chest.joints,chest.weights,reflector.material};
        };
        gen::lettering::strokes("SCRAM",.008f,.009f,[&](float l,float r,float lo,float hi) {
            b.tri(mark(l,lo),mark(r,lo),mark(r,hi));
            b.tri(mark(l,lo),mark(r,hi),mark(l,hi));
        });
    } else if (tactical) {
        box({0,1.344f,.14f},{.114f,.021f,.002f},reflector,chest);
    } else {
        for (int i=0;i<8;++i)
            box({-.105f+.03f*i,1.343f,.14f},{.0125f,.016f,.002f},i%2 ? reflector : badge,chest);
    }
    box({-.079f,1.359f,-.144f},{.025f,.028f,.005f},badge,chest);
    box({.077f,1.353f,-.145f},{.031f,.049f,.016f},webbing,chest);
    if (close) {
        box({.08f,1.443f,-.14f},{.003f,.048f,.003f},webbing,chest);
        box({.075f,1.37f,-.162f},{.021f,.012f,.002f},steel,chest);
        box({-.079f,1.357f,-.15f},{.014f,.016f,.003f},panel,chest);
        for (float s:{-1.f,1.f}) {
            box({s*.108f,1.436f,-.02f},{.034f,.028f,.098f},panel,chest);
            box({s*.108f,1.463f,-.02f},{.031f,.004f,.02f},tactical ? steel : badge,chest);
        }
    }
    if (!tactical) return;
    b.ellipsoid({0,1.75f,.006f},{.123f,.114f,.143f},close ? 18 : 10,close ? 10 : 6,webbing,head);
    box({0,1.716f,-.126f},{.106f,.039f,.012f},steel,head);
    for (int i=-1;i<=1;++i) {
        box({i*.075f,1.191f,-.141f},{.033f,.067f,.024f},panel,chest);
        box({i*.075f,1.221f,-.168f},{.033f,.023f,.004f},webbing,chest);
    }
}

}
