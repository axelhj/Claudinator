#pragma once

#include "gen/historic_paving.hpp"
#include "gen/drain_grate.hpp"
#include "gen/mews.hpp"
#include "gen/terrain_drape.hpp"

namespace gen::mews {

// The three arms share one pair of mitres at each bend. Beside the
// common path, fill the space out to the actual rear of each building.
inline void paving(std::vector<Vertex>& out,const TerrainSurface& ground,const Path& route,
                   std::uint64_t seed,int lod) {
    if (lod>1) return;
    const auto& line=route.line;
    std::array<glm::vec2,3> direction,side;
    for (int i=0;i<3;++i) {
        direction[i]=glm::normalize(line[i+1]-line[i]);
        side[i]={direction[i].y,-direction[i].x};
    }
    const auto join=[&](int i) {
        return (side[i]+side[i+1])/(1.f+glm::dot(side[i],side[i+1]));
    };
    const glm::vec2 normal[]={side[0],join(0),join(1),side[2]};
    const bool warm=seed%4<2;
    const auto floor=warm ? Surface{Material::Brick,{.825f,1.18f,1.16f}} :
                            Surface{Material::Paving,{.972f,.939f,.855f}};
    const Surface kerb{Material::Kerb,{.51f,.527f,.516f}};
    const auto start=out.size();
    const auto draw=[&](std::array<glm::vec2,4> ring,glm::vec2 along,Surface surface,float repeat) {
        std::vector<glm::dvec2> points(ring.begin(),ring.end());
        drape::polygon(out,ground,points,lod ? .052 : .016,[&](glm::dvec2 q,double y,glm::vec3 n) {
            const auto v=glm::vec2(q)-line[1];
            const glm::vec2 uv(glm::dot(v,along),glm::dot(v,glm::vec2(along.y,-along.x)));
            const float s=glm::dot(v,route.along),d=std::abs(glm::dot(v,route.across));
            const float wall=glm::clamp(route.halfWidth(s)-d,0.f,.85f);
            const float top=glm::smoothstep(route.first-1.5f,route.first+1.f,s);
            const float end=glm::smoothstep(route.last-1.f,route.last+1.5f,s);
            const float depth=(top-end)*(1.f-glm::smoothstep(3.f,6.6f,d));
            const float ao=glm::mix(.985f,.501f+.333f*wall,depth);
            return Vertex{{float(q.x),float(y),float(q.y)},n,uv*repeat,surface.tint*ao,
                          unsigned(surface.material),0};
        });
    };
    for (int i=0;i<3;++i) {
        const auto band=[&](float a,float b,Surface surface,float repeat) {
            draw({line[i]+a*normal[i],line[i]+b*normal[i],
                  line[i+1]+b*normal[i+1],line[i+1]+a*normal[i+1]},direction[i],surface,repeat);
        };
        const float h=kHalfWidth;
        if (lod) band(-h,h,floor,warm ? .66f : 1.33f);
        else {
            const float rim=h-.154f;
            band(-h,-rim,kerb,1.76f);
            band(-rim,rim,floor,warm ? .66f : 1.33f);
            band(rim,h,kerb,1.76f);
        }
    }
    const float a=std::max(1.38f,route.first+.23f);
    const float b=std::min(glm::distance(line[1],line[2])-1.38f,route.last-.23f);
    const float centre=glm::mix(a,b,seed%2 ? .375f : .625f);
    const float lo=centre-drain::half,hi=centre+drain::half;
    const float lip=kHalfWidth+2.f*drain::radius;
    const float hand=seed%4<2 ? -1.f : 1.f;
    for (float side:{-1.f,1.f}) {
        const auto depth=route.across*side;
        const auto gutter=[&](float l,float r,float rim) {
            const auto t=route.at(l),u=route.at(r);
            draw({t+depth*rim,u+depth*rim,u+depth*route.halfWidth(r),t+depth*route.halfWidth(l)},
                 route.along,{Material::Concrete,{.66f,.656f,.621f}},1.f);
        };
        if (side!=hand || std::min(route.halfWidth(lo),route.halfWidth(hi))<lip+.066f) {
            gutter(a,b,kHalfWidth);
            continue;
        }
        gutter(a,lo,kHalfWidth);
        gutter(lo,hi,lip);
        gutter(hi,b,kHalfWidth);
        drain::cover(centre,kHalfWidth+drain::radius,true,lod,
                     [&](float l,float r,float x,float y,Surface iron) {
            const auto t=route.at(l),u=route.at(r);
            draw({t+depth*x,u+depth*x,u+depth*y,t+depth*y},route.along,iron,1.f);
        });
    }
    stone::HistoricPaving::finish(out,start);
}

} // namespace gen::mews
