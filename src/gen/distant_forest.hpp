#pragma once

#include "rng.hpp"
#include "scene.hpp"

#include <algorithm>
#include <cmath>

namespace gen::treeline {

// Each strip is a small group of crowns, with both ends planted on the
// actual rendered triangles. Only its silhouette and canopy height are
// geometry. The forest underneath is shaded continuously out to the horizon.
inline constexpr std::uint32_t kCrowns=0x464F5253u;
struct Cover { float trees, paving; };

// Keep a stand off the features already draped on this particular tile.
// A 16 m cell also gives the trees a little room beside lanes and quays.
// Rasterise conservative bounds once, without requesting nearby layout tiles.
class Clearings {
    static constexpr int side=128;
    const float scale_;
    std::vector<std::uint8_t> occupied_;
    glm::ivec2 cell(glm::vec2 p) const {
        return glm::clamp(glm::ivec2(p*scale_),glm::ivec2(0),glm::ivec2(side-1));
    }

public:
    explicit Clearings(float span) : scale_(side/span) {}
    void mark(glm::vec2 lo,glm::vec2 hi) {
        if (occupied_.empty()) occupied_.resize(side*side);
        const auto first=cell(lo),last=cell(hi);
        for (int z=first.y;z<=last.y;++z)
            std::fill(occupied_.begin()+z*side+first.x,occupied_.begin()+z*side+last.x+1,1);
    }
    void reserve(const std::vector<Vertex>& mesh,std::size_t first) {
        const auto p=[&](std::size_t i) { return glm::vec2(mesh[i].pos.x,mesh[i].pos.z); };
        for (auto i=first;i+2<mesh.size();i+=3) {
            const auto a=p(i),b=p(i+1),c=p(i+2);
            mark(glm::min(a,glm::min(b,c)),glm::max(a,glm::max(b,c)));
        }
    }
    bool open(glm::vec2 a,glm::vec2 b) const {
        if (occupied_.empty()) return true;
        const auto lo=cell(glm::min(a,b)),hi=cell(glm::max(a,b));
        for (int z=lo.y;z<=hi.y;++z)
            for (int x=lo.x;x<=hi.x;++x) if (occupied_[z*side+x]) return false;
        return true;
    }
};

// A fixed axis prevents view-dependent rotation or swapping. Shade and
// pine fraction change by stand, with the late autumn colour and snow
// supplied by the renderer so a season change needs no new geometry.
inline void strip(std::vector<Vertex>& out,glm::vec2 a,float ya,glm::vec2 b,float yb,
                  float lift,glm::vec3 stand) {
    const auto normal=glm::normalize(glm::vec3(a.y-b.y,0.f,b.x-a.x));
    const auto vertex=[&](glm::vec2 p,float y,float u,float rise) {
        return Vertex{{p.x,y+rise-.48f,p.y},normal,{u,rise},stand,std::uint32_t(Material::Leaves),kCrowns};
    };
    const auto left=vertex(a,ya,0,0),right=vertex(b,yb,1,0);
    const auto l=vertex(a,ya,0,lift),r=vertex(b,yb,1,lift);
    out.insert(out.end(),{left,right,r,left,r,l});
}

template<class Sample,class Floor>
void add(std::vector<Vertex>& out,std::uint64_t seed,glm::ivec2 tile,float size,
         const Clearings& clearings,const Sample& sample,const Floor& floor) {
    constexpr int n=32;
    const float pitch=size/n;
    const bool wide=pitch>64.f;
    for (int j=0;j<n;++j) for (int i=0;i<n;++i) {
        const auto at=tile*n+glm::ivec2(i,j);
        Rng random(rng::hash(seed,0xF04E57,at.x,at.y,int(size)));
        const auto f=glm::vec2(random.uniform(.02f,.98f),random.uniform(.02f,.98f));
        const auto cover=sample(i,j,f);
        if (cover.paving>.035f || !random.chance((wide ? .43f : .91f)*glm::smoothstep(.085f,.70f,cover.trees)))
            continue;
        const auto centre=(glm::vec2(i,j)+f)*pitch;
        const float angle=random.uniform(0.f,3.14159265f);
        const auto extent=glm::vec2(std::cos(angle),std::sin(angle))*
            (random.uniform(11.f,22.f)*(wide ? 1.53f : 1.f));
        const auto a=centre-extent,b=centre+extent;
        const auto lo=centre-glm::abs(extent),hi=centre+glm::abs(extent);
        if (std::min(lo.x,lo.y)<.1f || std::max(hi.x,hi.y)>=size-.1f || !clearings.open(a,b)) continue;
        const auto ya=floor(a),yb=floor(b);
        if (!ya || !yb || std::min(*ya,*yb)<3.8f || std::max(*ya,*yb)>810.f ||
            std::abs(*ya-*yb)>glm::length(extent)*.95f) continue;
        const float mid=(*ya+*yb)*.5f;
        const auto y=floor(centre);
        if (!y || mid-*y>1.3f || *y-mid>3.5f) continue;
        const float pine=glm::clamp(.15f+.72f*glm::smoothstep(65.f,177.f,mid)+random.uniform(-.24f,.24f),.03f,.96f);
        const float height=random.uniform(11.f,18.5f)+pine*3.f;
        const auto stand=glm::vec3(pine,random.uniform(),random.uniform());
        strip(out,a,*ya,b,*yb,height,stand);
    }
}

} // namespace gen::treeline
