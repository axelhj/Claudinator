#pragma once

#include "gen/parcel_bend.hpp"
#include "gen/drain_grate.hpp"

namespace gen::parcel {

// Sweep one set of coursed bricks around both inner bends. Each piece
// meets the next on a shared cross-section, without overlaps under the
// buildings, the kerbs, or the two covers inset in the drainage course.
template<class Paving>
void bendPaving(const Paving& paving,const Ring& site,const Placement& front,const Placement& back) {
    using Section=Bend::Section;
    const Bend bend(front,back);
    const auto outside=[&](float y,bool left) {
        const auto a=site[left ? 0 : 1],b=site[left ? 3 : 2];
        return glm::vec2(glm::mix(a.x,b.x,(y-a.y)/(b.y-a.y)),y);
    };
    const auto apron=[&](bool left) {
        const auto edge=bend.rows[left ? 4 : 0];
        return Section{outside(edge.north.y,left),outside(edge.south.y,left)};
    };
    const auto a=apron(false),b=apron(true);
    const auto rim=[](const Placement& p,bool reverse) {
        const auto shape=p.outline.ring(p.footprint.min,p.footprint.max);
        const float k=reverse ? -1.f : 1.f;
        return Ring{{k*shape[0],k*shape[1],k*shape[2],k*shape[6]},4};
    };
    paving.perimeter({{site[0],site[1],a.north,b.north},4},rim(front,false),true,front.seed);
    paving.perimeter({{site[2],site[3],b.south,a.south},4},rim(back,true),true,front.seed);

    const Surface brick{Material::Brick,front.seed%2 ? glm::vec3(.554f,.839f,.976f) : glm::vec3(.684f,.796f,.827f)};
    constexpr Surface coping{Material::Kerb,{.334f,.336f,.313f}};
    constexpr Surface slot{Material::Kerb,{.247f,.255f,.241f}};
    constexpr auto radius=drain::radius;

    const auto strip=[&](const Section& l,const Section& r,int k) {
        const auto axis=glm::normalize(r.centre()-l.centre());
        const auto length=glm::distance(l.centre(),r.centre());
        const auto panel=[&](glm::vec2 p,glm::vec2 q,glm::vec2 u,glm::vec2 v,Surface finish) {
            const std::array ring{p,q,u,v};
            // One bond across the whole lot. The mason cuts the setts to
            // meet the bend, without changing their size at the joints.
            if (finish.material==Material::Brick)
                paving.course(ring,finish,{0,0},{1,0},.736f,{},&bend);
            else paving.course(ring,finish,l.centre(),axis,1.64f,{},&bend);
        };
        for (const float side:{-1.f,1.f}) {
            const auto edge=[&](const Section& s){return side>0 ? s.north : s.south;};
            const auto inner=[&](const Section& s) {
                const auto depth=paving.lod ? 0.f : std::min(.258f,.145f*s.width());
                return edge(s)-side*s.normal()*depth;
            };
            if (!paving.lod) panel(edge(l),edge(r),inner(r),inner(l),coping);
            panel(inner(l),inner(r),r.centre()+side*radius*r.normal(),l.centre()+side*radius*l.normal(),brick);
        }
        const auto line=[&](float x,float offset) {
            return glm::mix(l.centre()+offset*l.normal(),r.centre()+offset*r.normal(),x/length);
        };
        const auto tile=[&](float x,float y,float lo,float hi,Surface metal) {
            panel(line(x,lo),line(y,lo),line(y,hi),line(x,hi),metal);
        };
        const auto channel=[&](float lo,float hi) {
            if (paving.lod) return tile(lo,hi,-radius,radius,slot);
            // Jointed granite gutter. The iron lids take the place of
            // complete stones, with the same width and crossfall.
            const int count=std::max(1,int(std::round((hi-lo)/.733f)));
            const float size=(hi-lo)/count;
            Rng r(rng::hash(front.seed,0x8216,k,lo>0.f));
            for (int i=0;i<count;++i) {
                const float start=lo+i*size,last=i+1==count ? hi : lo+(i+1)*size;
                tile(start,start+.018f,-radius,radius,{Material::Concrete,{.161f,.161f,.157f}});
                const auto colour=glm::vec3(.435f,.424f,.398f)*r.uniform(.78f,1.12f);
                tile(start+.018f,last,-radius,radius,{Material::Kerb,colour});
            }
        };
        if (k==0 || k==3) {
            const auto x=length*.5f;
            channel(0,x-drain::half);
            drain::cover(x,0,k==0,paving.lod,tile);
            channel(x+drain::half,length);
        } else channel(0,length);
    };
    strip(a,bend.rows.front(),-1);
    for (int i=0;i<4;++i) strip(bend.rows[i],bend.rows[i+1],i);
    strip(bend.rows.back(),b,4);
}

} // namespace gen::parcel
