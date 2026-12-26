#pragma once

#include "gen/interior.hpp"
#include "mesh.hpp"

#include <cmath>

namespace gen {

template<class Block>
void buildVerticalCore(MeshBuilder& m, const InteriorPlan& p, int floor, float y0, float y1, bool detail, Block block) {
    constexpr Surface metal{Material::Aluminum, {.68f, .71f, .74f}};
    constexpr Surface oak{Material::TrimPaint,{.27f,.145f,.073f}};
    constexpr Surface plaster{Material::TrimPaint,{.71f,.67f,.59f}};
    constexpr Surface trim{Material::TrimPaint,{.12f,.15f,.17f}};
    const bool home = p.use == InteriorUse::House;
    if (p.shaft) {
        const auto& s=*p.shaft;
        const float x=s.centre().x, z=s.max.y;
        block({s.min.x,y0,s.min.y},{s.max.x,y1,z},plaster);
        if (detail) {
            // Recessed twin doors between stone jambs. Keep controls and
            // reveals on the lobby side of the solid collision column.
            for (float side : {-1.f,1.f}) {
                const float a=x+.98f*side;
                block({a-.25f,y0,z},{a+.25f,y1,z+.15f},trim,false);
                const float door=x+.358f*side;
                block({door-.348f,y0+.018f,z},{door+.348f,y0+2.28f,z+.038f},metal,false);
                const float rail=x+.72f*side;
                block({rail-.026f,y0,z+.04f},{rail+.026f,y0+2.32f,z+.15f},metal,false);
            }
            block({x-.73f,y0+2.29f,z},{x+.73f,y1,z+.14f},trim,false);
            block({x-.73f,y0,z},{x+.73f,y0+.018f,z+.18f},metal,false);
            block({x+.86f,y0+.92f,z+.15f},{x+1.04f,y0+1.3f,z+.18f},metal,false);
            const Surface lit{Material::TrimPaint,{2.1f,1.35f,.48f}};
            for (float h : {1.03f,1.18f})
                block({x+.92f,y0+h,z+.18f},{x+.98f,y0+h+.045f,z+.19f},lit,false);
            block({x-.25f,y0+2.38f,z+.14f},{x+.25f,y0+2.52f,z+.16f},metal,false);
            const float dot=x-.2f+.05f*(floor%8);
            block({dot,y0+2.4f,z+.16f},{dot+.04f,y0+2.5f,z+.19f},lit,false);
        }
    }
    if (!p.stairs) return;
    const auto& s=*p.stairs;
    const float left=s.min.x, right=s.max.x, a=s.min.y, b=s.max.y;
    const auto steps=interiorStairs(p,floor);
    const auto finish=home ? oak : trim;
    if (p.enclosed || (floor>0 && steps.empty())) {
        const float top=p.enclosed ? y1 : y0+1.06f;
        for (const float x : {left-.12f,right}) {
            block({x,y0,a},{x+.12f,top,b},plaster);
            block({x-.01f,y0,a-.01f},{x+.13f,y0+.12f,b+.01f},finish,false);
        }
        if (p.switchback) block({left-.12f,y0,b},{right+.12f,y1,b+.12f},plaster);
        if (steps.empty()) {
            if (p.switchback) block({left,y0,a-.1f},{s.centre().x,y0+1.07f,a},finish);
            else {
                const float z=p.reverse ? b : a;
                block({left,y0,z-.045f},{right,y0+1.07f,z+.045f},finish);
            }
        }
    }
    if (steps.empty()) return;
    for (std::size_t k=0; k<steps.size(); ++k) {
        const auto& step=steps[k];
        block(step.lo,step.hi,home ? step.surface : plaster);
        if (p.switchback && step.hi.x-step.lo.x>s.size().x*.8f) continue;
        for (float x : {step.lo.x+.045f,step.hi.x-.045f}) {
            const float y=step.hi.y, z=(step.lo.z+step.hi.z)*.5f;
            block({x-.04f,y-.29f,step.lo.z},{x+.04f,y+.06f,step.hi.z},finish,false);
            if (!p.enclosed && (k%3==0 || k+1==steps.size()))
                block({x-.024f,y,z-.024f},{x+.024f,y+.93f,z+.024f},finish,false);
        }
    }
    const auto rail=[&](float x,float start,float end,float low,float high) {
        const float rise=high-low, length=std::hypot(rise,end-start);
        const glm::vec3 run(0,rise/length,(end-start)/length);
        const Frame f{{x,low+1.f,start},run,{0,run.z,-run.y},{-1,0,0}};
        m.surface=home ? oak : metal;
        m.block(f,{{0,-.04f},{length,.04f}},-.045f,.045f);
    };
    const float top=steps.back().hi.y;
    if (p.switchback) {
        const float mid=(y0+top)*.5f, turn=b-1.19f, x=s.centre().x;
        // The entire stair footprint is cut out of the slab. The spine
        // inside that cut must reach the next floor, past the ceiling.
        block({x - .05f, y0, a}, {x + .05f, top, turn}, plaster);
        if (home && !p.enclosed) {
            // Support the exposed half landing and return the rail around it.
            for (float post : {left+.055f,right-.055f}) {
                block({post-.055f,y0,b-.11f},{post+.055f,mid-.18f,b},finish);
                block({post-.045f,mid,turn},{post+.045f,mid+1.f,turn+.09f},finish,false);
                block({post-.045f,mid+.96f,turn+.09f},{post+.045f,mid+1.04f,b-.09f},finish,false);
            }
            block({left,mid+.96f,b-.09f},{right,mid+1.04f,b},finish,false);
            for (int j=0;j<=10;++j) {
                const float u=glm::mix(left+.05f,right-.05f,j/10.f);
                block({u-.025f,mid,b-.07f},{u+.025f,mid+.96f,b-.02f},finish,false);
            }
        }
        rail(left+.065f,a,turn,y0,mid);
        rail(right-.065f,turn,a,mid,top);
    } else for (float x : {left+.055f,right-.055f})
        rail(x,p.reverse?b:a,p.reverse?a:b,y0,top);
}

} // namespace gen
