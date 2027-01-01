#pragma once

#include "gen/forest_sample.hpp"
#include "gen/forest_stand.hpp"
#include "gen/upland.hpp"
#include "scene.hpp"

#include <algorithm>
#include <cmath>

namespace gen::treeline {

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

inline void strip(std::vector<Vertex>& out,glm::vec2 a,float ya,glm::vec2 b,float yb,
                  float lift,glm::vec3 stand,float radius=0.f) {
    const auto normal=glm::normalize(glm::vec3(a.y-b.y,0.f,b.x-a.x));
    const auto vertex=[&](glm::vec2 p,float y,float u,float rise) {
        return Vertex{{p.x,y+rise-.48f,p.y},normal,{u,rise>0.f ? lift : -lift},stand,
                      std::uint32_t(Material::Leaves),kCrowns};
    };
    if (radius<=0.f) radius=glm::length(a-b)*.5f;
    const auto left=vertex(a,ya,-radius,0),right=vertex(b,yb,radius,0);
    const auto l=vertex(a,ya,-radius,lift),r=vertex(b,yb,radius,lift);
    out.insert(out.end(),{left,right,r,left,r,l});
}

constexpr int kCandidates=128;

// One strip represents the tallest crown among four planting squares.
// The lower branch covers palms and figs. The upper branch approximates
// the measured distribution of hardwoods rising above that canopy.
inline float jungleHeight(float u) {
    return std::max(15.f+17.f*u,54.6f-76.5f*(1.f-u));
}

inline glm::ivec2 rootSquare(std::uint64_t seed,glm::ivec2 patch,bool wide) {
    if (wide) {
        const auto pick=rng::hash(seed,0xF04D,patch.x,patch.y);
        patch=patch*4+glm::ivec2(int(pick&3),int((pick>>2)&3));
    }
    auto root=patch*2;
    float threshold=1.f;
    for (int k=0;k<4;++k) {
        const auto square=patch*2+glm::ivec2(k%2,k/2);
        const auto chance=ForestSample(seed,square).chance;
        if (chance<threshold) root=square,threshold=chance;
    }
    return root;
}

struct Card {
    float radius, height;
    glm::vec3 stand;
};

// A distant root still uses its actual species dimensions, including
// the margins around its silhouette in the baked side view.
inline Card temperateCard(const town::Plan* plan,Stands& cache,std::uint64_t seed,glm::ivec2 square,
                          glm::dvec2 offset,float y,float pines,Rng random) {
    Stand stand{};
    if (plan) {
        const auto p=(glm::dvec2(square)+offset)*double(ForestSample::pitch);
        stand=standAt(cache,*plan,p);
    } else {
        // Outer tiles have no district data. Keep a coherent local stand
        // without querying the detailed road or soil surveys for every tree.
        const auto area=glm::ivec2(glm::floor(glm::dvec2(square)/13.));
        Rng pick(rng::hash(seed,0x57B,area.x,area.y));
        stand={pick.chance(pines) ? conifer(pick,y<70.f) : leafyTree(pick),pick.uniform()};
    }
    auto model=stand.lead;
    if (!random.chance(.89f)) model=random.chance(pines) ? conifer(random,y<70.f) : leafyTree(random);
    const auto tree=treeGrowth(model,stand.age,y,false,false,seed,square,random);
    const auto radius=crownRadius(model),height=1.f/matureScale(model,1.f);
    const auto scale=std::min({tree.scale,5.75f/radius,y>615.f ? 20.f*upland::stature(y)/height : tree.scale});
    return {radius*scale,height*scale,{(float(model)+.5f)/kFirstBush,tree.yaw/6.2831853f,tree.tone}};
}

template<class Sample,class Floor>
void add(std::vector<Vertex>& out,std::uint64_t seed,glm::ivec2 tile,float size,
         const Clearings& clearings,const Sample& sample,const Floor& floor,bool jungle=false,bool regional=false,const town::Plan* plan=nullptr) {
    Stands cache;
    constexpr int n=kCandidates;
    const bool wide=size>2048.f;
    const auto weights=terrain::geography::at(seed,(glm::dvec2(tile)+.5)*double(size));
    const auto base=tile*(int(size)/ForestSample::pitch);
    for (int j=0;j<n;++j) for (int i=0;i<n;++i) {
        const auto patch=tile*n+glm::ivec2(i,j);
        const auto square=rootSquare(seed,patch,wide);
        ForestSample candidate(seed,square);
        if (candidate.chance>(jungle ? .99f : .85f)) continue;
        const auto centre=glm::vec2((glm::dvec2(square-base)+candidate.offset)*double(ForestSample::pitch));
        const auto lookup=centre*(32.f/size);
        const auto cover=sample(i/4,j/4,lookup-glm::vec2(i/4,j/4));
        if (cover.paving>.035f || cover.trees<.08f || candidate.chance>cover.trees) continue;
        const auto group=glm::ivec2(glm::floor(glm::dvec2(square)*.5));
        Rng roll(rng::hash(seed,0xF04E,group.x,group.y));
        if (roll.uniform()>std::min(.96f,cover.trees+.14f)) continue;
        const auto y=floor(centre);
        if (!y || *y>=terrain::kAlpineGrassLimit) continue;
        auto& random=candidate.random;
        const auto saved=random;
        const float angle=random.uniform(0.f,3.14159265f);
        Card card{};
        if (jungle) {
            card.radius=random.uniform(9.5f,13.4f);
            card.height=jungleHeight(random.uniform());
            card.radius+=.36f*std::max(0.f,card.height-23.f);
            card.stand={0.f,random.uniform(),random.uniform()};
        } else {
            auto pine=glm::clamp(.15f+.72f*glm::smoothstep(65.f,177.f,*y)+random.uniform(-.24f,.24f),.03f,.96f);
            if (regional) pine=terrain::geography::conifers(pine,*y,weights.pines);
            card=temperateCard(wide ? nullptr : plan,cache,seed,square,candidate.offset,*y,pine,saved);
        }
        const float radius=card.radius;
        const auto extent=glm::vec2(std::cos(angle),std::sin(angle))*radius;
        const auto a=centre-extent,b=centre+extent;
        const auto reach=glm::vec2(radius);
        const auto lo=centre-reach,hi=centre+reach;
        if (std::min(lo.x,lo.y)<.1f || std::max(hi.x,hi.y)>=size-.1f || !clearings.open(lo,hi)) continue;
        // The tropical card rotates around a single trunk. Check the
        // slope at the roots independently of the crown overhang.
        const auto foothold=jungle ? extent*(5.f/radius) : extent;
        const auto ya=floor(centre-foothold),yb=floor(centre+foothold);
        if (!ya || !yb || std::min(*ya,*yb)<3.8f || std::max(*ya,*yb)>=terrain::kAlpineGrassLimit ||
            std::abs(*ya-*yb)>glm::length(foothold)*.95f) continue;
        const float mid=(*ya+*yb)*.5f;
        if (mid-*y>1.3f || *y-mid>3.5f) continue;
        strip(out,a,jungle ? *y : *ya,b,jungle ? *y : *yb,card.height,card.stand,radius);
    }
}

}
