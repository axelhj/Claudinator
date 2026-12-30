#pragma once

#include "gen/armoury.hpp"
#include "gen/bend_paving.hpp"
#include "gen/drain_grate.hpp"
#include "gen/historic_paving.hpp"
#include "gen/parcel_clip.hpp"
#include "gen/parcel_ground.hpp"

#include <span>

namespace gen::parcel {

// Work in the parent lot's street coordinates. Cut the paving before
// draping it over the original terrain triangles in each receiving cell.
// No pad under either house, and no depth overlap at the channel strips.
struct Paving {
    std::vector<Vertex>& out;
    const TerrainSurface& surface;
    glm::dvec2 centre;
    glm::vec2 side,front;
    int lod;

    void course(std::span<const glm::vec2> ring,Surface stone,glm::vec2 start,glm::vec2 along,
                float repeat,glm::vec3 lane={},const Bend* bend=nullptr) const {
        if (ring.size()<3) return;
        std::vector<glm::dvec2> edge;
        edge.reserve(ring.size());
        for (auto v:ring) edge.push_back(centre+glm::dvec2(side*v.x+front*v.y));
        drape::polygon(out,surface,edge,lod ? .052 : .016,[&](glm::dvec2 p,double y,glm::vec3 n) {
            const auto v=glm::vec2(p-centre);
            const glm::vec2 q(glm::dot(v,side),glm::dot(v,front));
            const glm::vec2 uv(glm::dot(q-start,along),glm::dot(q-start,glm::vec2(along.y,-along.x)));
            auto tint=stone.tint;
            if (bend) {
                const auto edge=bend->rows.front().centre().x;
                const float end=glm::smoothstep(edge-.93f,edge+1.3f,std::abs(q.x));
                const float wall=std::min(bend->wall(q.x,true)-q.y,q.y-bend->wall(q.x,false));
                const float light=glm::smoothstep(.064f,1.14f,wall);
                tint*=glm::mix(.456f+.414f*light,1.f,end);
            } else if (lane.z>0.f) {
                // Darker against the facing walls, open to daylight at the
                // two passages. Keep the centre joint a separate material.
                const float end=glm::smoothstep(lane.z-2.1f,lane.z+.65f,std::abs(q.x));
                const float wall=glm::smoothstep(0.f,.85f,std::min(q.y-lane.x,lane.y-q.y));
                tint*=glm::mix(.54f+.244f*wall,1.f,end);
            }
            return Vertex{{float(p.x),float(y),float(p.y)},n,uv*repeat,tint,unsigned(stone.material),0};
        });
    }

    void perimeter(const Ring& site,const Ring& house,bool shared,std::uint64_t seed) const {
        for (int i=0;i<site.count;++i) {
            if (shared && i==2) continue;
            const auto a=site[i],b=site.next(i);
            const std::array<glm::vec2,4> pavement{a,b,house.next(i),house[i]};
            const bool wide=shared && i!=0;
            const bool brick=wide && seed%4==0;
            const auto line=glm::normalize(b-a);
            const auto stone=brick ? Surface{Material::Brick,{.81f,1.08f,1.16f}} :
                             wide ? Surface{Material::Paving,{1,1,1}} :
                             Surface{Material::Kerb,i ? glm::vec3(.476f,.495f,.482f) : glm::vec3(.773f,.757f,.688f)};
            if (wide && !brick) course(pavement,stone,a,{line.y,-line.x},1.6f);
            else course(pavement,stone,a,line,brick ? .66f : 1.f);
        }
    }

    void alley(const Ring& ring,const Placement& p,const Placement& back) const {
        const float top=ring[0].y,low=ring[2].y,mid=.5f*(top+low);
        const float half=.5f*std::min(p.footprint.size().x,back.footprint.size().x);
        const float x=ring[1].x;
        std::vector<Footprint> holes;
        if (armoury::fits(p)) {
            const float c=p.footprint.centre().x;
            holes.push_back({{c-armoury::halfRun,top-armoury::width},{c+armoury::halfRun,top}});
        }
        const auto parts=floorSections({{-x,low},{x,top}},holes);
        const auto band=[&](float lo,float hi,Surface surface,float repeat,float a=-1.e4f,float b=1.e4f) {
            for (auto section:parts) {
                section.min.x=std::max(section.min.x,a);
                section.max.x=std::min(section.max.x,b);
                section.min.y=std::max(section.min.y,lo);
                section.max.y=std::min(section.max.y,hi);
                const auto cut=clip(ring,section);
                course({cut.v.data(),std::size_t(cut.count)},surface,{0,mid},{1,0},repeat,{low,top,half});
            }
        };
        // Retain the gutter in the middle distance. Close up, a brick
        // or dark concrete lane also has drainage stones at the walls.
        const bool brick=p.seed%3==0;
        const auto path=brick ? Surface{Material::Brick,{.715f,1.197f,1.267f}} :
                                 Surface{Material::Concrete,{.58f,.582f,.565f}};
        constexpr Surface edging{Material::Kerb,{.51f,.53f,.52f}};
        const float rim=lod ? 0.f : .34f;
        if (!lod) band(low,low+rim,edging,1.16f);
        band(low+rim,mid-drain::radius,path,brick ? .727f : 1.f);
        // Both inlets are out beyond the landing and stair guardrails.
        const float offset=std::clamp(.65f*half,5.25f,8.5f);
        const auto channel=[&](float a,float b) {
            band(mid-drain::radius,mid+drain::radius,{Material::Kerb,{.362f,.373f,.382f}},2.16f,a,b);
        };
        channel(-x,-offset-drain::half);
        channel(-offset+drain::half,offset-drain::half);
        channel(offset+drain::half,x);
        const bool left=(rng::hash(p.seed,0x4316)%2)==1;
        for (float at:{-offset,offset})
            drain::cover(at,mid,(at<0)==left,lod,[&](float l,float r,float a,float b,Surface metal) {
                band(a,b,metal,1.f,l,r);
            });
        band(mid+drain::radius,top-rim,path,brick ? .727f : 1.f);
        if (!lod) band(top-rim,top,edging,1.16f);
    }

    void draw(const Placement& p,const Placement* rear) const {
        if (lod>1 || !p.outline.angular() || p.outline.shape==town::Profile::RearWing) return;
        const auto start=out.size();
        const auto site=pavingRing(p),house=p.outline.ring(p.footprint.min,p.footprint.max);
        if (p.outline.shape!=town::Profile::StreetWing) perimeter(site,house,false,p.seed);
        else if (rear && rear->plot==p.plot && rear->outline.shape==town::Profile::RearWing) {
            if (p.outline.curved()) {
                bendPaving(*this,site,p,*rear);
                stone::HistoricPaving::finish(out,start);
                return;
            }
            const float a=p.footprint.min.y,b=-rear->footprint.min.y;
            const auto edge=[&](int from,int to,float level) {
                const auto q=glm::mix(site[from],site[to],(level+site[0].y)/(2.f*site[0].y));
                return glm::vec2(q.x,level);
            };
            const auto lo=edge(3,0,b),hi=edge(2,1,b);
            const auto left=edge(3,0,a),right=edge(2,1,a);
            perimeter({{site[0],site[1],right,left},4},house,true,p.seed);
            auto back=rear->outline.ring(rear->footprint.min,rear->footprint.max);
            for (auto& v:back.vertices) v=-v;
            perimeter({{site[2],site[3],lo,hi},4},back,true,p.seed);
            alley({{left,right,hi,lo},4},p,*rear);
        }
        stone::HistoricPaving::finish(out,start);
    }
};

} // namespace gen::parcel
