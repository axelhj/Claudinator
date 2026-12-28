#pragma once
#include "gen/plant_parts.hpp"
#include <algorithm>
#include <cmath>

namespace gen::plant {
// Extra geometry only. All attachment points are passed in by the original
// generator and we never advance its random streams.
class CloseGrowth {
    std::vector<Vertex>& out;
    Rng rng;
    bool dense;
    static constexpr glm::vec3 up{0,1,0};

    // Two folded halves with a lighter ridge along the centre vein.
    void blade(glm::vec3 start, glm::vec3 axis, glm::vec3 wing, glm::vec3 tint) {
        const auto tip=start+axis;
        const auto mid=start+.46f*axis+up*(.44f*glm::length(wing));
        for (float sign : {-1.f,1.f}) {
            const auto edge=start+.40f*axis+sign*wing;
            const auto n=glm::normalize(up+.66f*sign*glm::normalize(wing));
            const Brush leaf{Material::Leaves,tint*glm::vec3(.85f,.97f,.88f),kSolid};
            const Brush rib{Material::Leaves,tint*1.28f,kSolid};
            // The nearest tier gets a rounded outline and a bent tip,
            // not a scaled image. Each half has four separate triangles.
            if (dense) {
                const auto shoulder=start+.23f*axis+sign*.82f*wing;
                const auto point=start+.71f*axis+sign*.64f*wing-up*(.2f*glm::length(wing));
                for (auto p:{start,mid,shoulder,mid,edge,shoulder,mid,point,edge,mid,tip,point}) {
                    const bool ridge=p==mid || p==start || p==tip;
                    const float u=glm::dot(p-start,axis)/glm::dot(axis,axis);
                    vertex(out,p,glm::normalize(n+up*(.47f-u)),{u,ridge ? .5f : sign*.5f+.5f},ridge ? rib : leaf);
                }
                continue;
            }
            for (auto p : {start,mid,edge,mid,tip,edge}) {
                const bool centre=p==mid;
                vertex(out,p,n,{p==start ? 0.f : p==tip ? 1.f : .45f,p==edge ? sign*.5f+.5f : .5f},
                       centre ? rib : leaf);
            }
        }
    }

public:
    CloseGrowth(std::vector<Vertex>& v,std::uint64_t seed,bool inside=false)
        : out(v),rng(rng::hash(seed,inside ? 713 : 712)),dense(inside) {}

    // Raised, tapered root flares continue into the stem below eye height.
    void roots(glm::vec3 base, glm::vec3 top, float radius, const Brush& bark) {
        for (int i=0;i<9;++i) {
            const float a=i*.69813f+rng.uniform(-.17f,.17f);
            const glm::vec3 dir(std::cos(a),0,std::sin(a));
            const float rise=std::min((top.y-base.y)*.65f,.57f+radius*rng.uniform(1.3f,3.8f));
            const auto along=[&](float h) { return glm::mix(base,top,h/(top.y-base.y)); };
            const auto shoulder=along(.42f)+dir*radius*1.18f;
            const auto end=along(.30f)+dir*radius*rng.uniform(2.1f,3.3f);
            tube(out,along(rise)+dir*.52f*radius,shoulder,.12f*radius,.34f*radius,6,bark);
            tube(out,shoulder,end,.35f*radius,.04f*radius,6,bark);
        }
    }

    // A flared base hides the angular intersection of straight branch tubes.
    void collar(glm::vec3 root, glm::vec3 limb, float radius, const Brush& bark) {
        const auto axis=glm::normalize(limb-root);
        const auto bottom=root-axis*(.68f*radius);
        const auto ridge=root+axis*(.32f*radius);
        const auto end=root+axis*std::min(glm::length(limb-root)*.86f,2.1f*radius);
        // Sink the small end rings into the parent and child. An open
        // bottom ring can otherwise be seen when looking straight up.
        const auto lower=root-axis*(.24f*radius);
        tube(out,bottom,lower,.09f*radius,.96f*radius,6,bark);
        tube(out,lower,ridge,.96f*radius,1.10f*radius,6,bark,.44f*radius);
        tube(out,ridge,end,1.10f*radius,.60f*radius,6,bark,radius);
        tube(out,end,glm::mix(end,limb,.10f),.60f*radius,.04f*radius,6,bark,
             radius+glm::length(end-ridge));
    }

    void shoot(glm::vec3 start, glm::vec3 end, glm::vec3 tint, const Brush& bark, bool bare=false) {
        const auto axis=glm::normalize(end-start);
        auto side=glm::normalize(glm::cross(axis,up));
        const auto bend=glm::mix(start,end,.62f)+side*rng.uniform(-.12f,.12f);
        tube(out,start,bend,.016f,.009f,4,bark);
        tube(out,bend,end,.010f,.003f,3,bark);
        for (float sign : {-1.f,1.f}) {
            const auto tip=end+sign*side*rng.uniform(.14f,.32f)+up*rng.uniform(-.16f,.12f);
            tube(out,bend,tip,.008f,.002f,3,bark);
            if (bare) continue;
            const auto forward=glm::normalize(tip-bend);
            const auto across=glm::normalize(glm::cross(forward,up));
            for (int j=0;j<7;++j) {
                float t=.19f+.13f*j;
                const auto p=glm::mix(bend,tip,t);
                float len=rng.uniform(.10f,.18f);
                const auto away=across*(j%2 ? 1.f : -1.f);
                blade(p,len*(away+.58f*forward+up*rng.uniform(-.64f,.35f)),
                      len*.24f*(forward-.58f*away),tint*rng.uniform(.87f,1.4f));
            }
        }
    }

    void needles(glm::vec3 root, glm::vec3 end, glm::vec3 side, glm::vec3 tint,const Brush& bark) {
        const auto start=glm::mix(root,end,.74f);
        const auto tip=end+side*.35f+glm::normalize(end-root)*.25f-up*.22f;
        tube(out,start,tip,.012f,.004f,3,bark);
        const int count=dense ? 36 : 19;
        for (int j=0;j<count;++j) {
            const auto p=glm::mix(start,tip,float(j)/count);
            const auto dir=up*std::cos(j*2.4f)+side*std::sin(j*2.4f);
            const auto v=glm::normalize(dir+.58f*glm::normalize(tip-start));
            const auto across=glm::normalize(glm::cross(v,tip-start));
            const Brush b{Material::Leaves,tint*rng.uniform(.92f,1.56f),kSolid};
            const auto n=glm::normalize(up+.65f*v);
            vertex(out,p-.006f*across,n,{0,0},b);
            vertex(out,p+.006f*across,n,{0,1},b);
            vertex(out,p+v*rng.uniform(.09f,.18f),n,{1,.5f},b);
        }
    }

    void palm(glm::vec3 from,glm::vec3 to,glm::vec3 side,float t,glm::vec3 tint) {
        const auto dir=glm::normalize(to-from);
        const float reach=.10f+.85f*std::sin(t*3.141593f);
        for (float sign : {-1.f,1.f}) for (int i=0;i<(dense ? 4 : 2);++i) {
            const auto f=dense ? .08f+i*.25f : .25f+i*.5f;
            const float fall=dense ? rng.uniform(.26f,.58f) : .52f;
            blade(glm::mix(from,to,f),reach*(sign*side+.25f*dir-fall*up),
                  (dense ? .024f : .039f)*dir,tint*rng.uniform(.74f,1.32f));
        }
    }
};
}
