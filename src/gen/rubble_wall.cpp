#include "gen/ruins.hpp"
#include "gen/blast_openings.hpp"
#include "gen/parcel_damage.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {
namespace {

constexpr Surface concrete{Material::Concrete,{.32f,.29f,.26f}};
constexpr Surface brick{Material::Brick,{.34f,.21f,.14f}};
constexpr Surface iron{Material::Aluminum,{.18f,.15f,.12f}};

// Project each missing strip onto the corresponding face of the podium.
// The setbacks above it have their own wall origins and lengths. Union the
// openings on each storey first so two overlapping strikes never pay twice.
struct Load {
    Footprint base;
    std::vector<blast::Opening> walls;
    float slabs=0.f;

    Load(const InteriorPlan& plan,const fire::Structure& s) : base(plan.floors.front().bounds) {
        const auto perimeter=parcel::perimeter(base,plan.outline);
        for (const auto& floor:plan.floors) {
            for (const auto& b:s.breaches) if (!b.glassOnly)
                if (!b.airborne && b.bottom==floor.base && b.top==floor.top && b.radius>0.f)
                    blast::exposures(walls,floor.bounds,floor.base,floor.top,b,plan.outline);
            if (fire::deckHits(s.breaches,floor.base,true)<fire::kSlabFailureHits) continue;
            const auto hole=parcel::deckArea(floor.bounds,plan.outline,blast::rim);
            // Equivalent loose volume of concrete, floor finish and contents,
            // spread over the length of the supporting walls.
            slabs+=.21f*hole/perimeter;
        }
    }

    float at(const Wall& wall,float x) const {
        float amount=slabs;
        for (const auto& opening:walls) {
            if (opening.frame.out!=wall.frame.out) continue;
            const float dx=glm::dot(opening.frame.origin-wall.frame.origin,wall.frame.right);
            const float spread=1.48f+std::min(1.65f,opening.frame.origin.y*.015f);
            const float length=std::min(x+spread,dx+opening.hi)-std::max(x-spread,dx+opening.lo);
            amount+=.18f*opening.height*std::max(0.f,length)/(2.f*spread);
        }
        return amount;
    }
};

struct Ridge {
    std::array<glm::vec3,6> row;
    float height;
    float grade=0.f;
};

Ridge profile(const Frame& f,float x,glm::vec3 direction,float load,float footing,std::uint64_t seed) {
    Rng r(seed);
    const float h=std::sqrt(load)*r.uniform(1.07f,1.36f);
    const float width=std::min(6.7f,(.52f+h*1.41f)*r.uniform(.88f,1.13f));
    const auto at=[&](float d,float y) {
        return f.at(x,y)+direction*(d*width);
    };
    return {{{at(0,h*.61f-.026f),at(.23f,h-.019f),at(.48f,h*r.uniform(.60f,.84f)-.02f),
              at(.76f,h*r.uniform(.17f,.36f)-.04f),at(1.f,-.066f),at(1.f,footing)}},h};
}

// Sample the very triangles used by the static body. Loose fragments can
// project slightly above the surface but do not each need a physics body.
glm::vec3 surface(const Ridge& a,const Ridge& b,float x,int band,float d) {
    const auto p=a.row[band],q=b.row[band],u=a.row[band+1],v=b.row[band+1];
    if (x+d<=1.f) return p+(q-p)*x+(u-p)*d;
    return v+(u-v)*(1.f-x)+(q-v)*(1.f-d);
}

void fragments(MeshBuilder& m,const Ridge& a,const Ridge& b,int lod,std::uint64_t seed) {
    if (lod>=2) return;
    Rng r(seed);
    const float height=(a.height+b.height)*.5f;
    const int count=std::clamp(int(7.f+10.f*height),7,36)/(lod ? 4 : 1);
    for (int i=0;i<count;++i) {
        const float x=r.uniform(.09f,.91f),d=r.uniform(.2f,3.8f);
        const auto p=surface(a,b,x,int(d),d-int(d));
        if (p.y<glm::mix(a.grade,b.grade,x)+.018f) continue;
        const float angle=r.uniform(0.f,6.283185f);
        const bool panel=i%7==0,beam=i%11==4;
        const float scale=std::min(.65f,.14f+.26f*height);
        const float len=scale*(panel ? 1.f : beam ? 1.53f : r.uniform(.25f,.73f));
        const float half=beam ? .042f : panel ? len*.62f : len*r.uniform(.31f,.81f);
        const float thick=beam ? .045f : panel ? .066f : r.uniform(.046f,.132f);
        const auto u=glm::vec3(std::cos(angle),r.uniform(-.52f,.52f),std::sin(angle))*len;
        const auto v=glm::vec3(-std::sin(angle),r.uniform(-.31f,.31f),std::cos(angle))*half;
        const auto w=glm::normalize(glm::cross(v,u))*thick;
        m.surface=beam ? iron : !panel && i%4==1 ? brick : concrete;
        m.surface.tint*=r.uniform(.46f,1.56f);
        m.beam(p-u-v-w*.68f,p+u-v-w*.68f,v*2.f,w*2.f);
        if (!panel || lod) continue;
        m.surface=iron;
        for (float j:{-.57f,.17f,.62f}) {
            const auto start=p+u*.88f+v*j;
            m.beam(start,start+u*r.uniform(.29f,.72f)+w,.018f*glm::normalize(v),.018f*glm::normalize(w));
        }
    }
}

} // namespace

void rubbleWall(MeshBuilder* mesh,CellColliders* collision,const Placement& p,const fire::Structure& s,
                const InteriorPlan& plan,int lod,const terrain::Island* land,glm::dvec2 origin) {
    if (!s.steel || s.industrial || s.ruined() || s.breaches.empty() || plan.floors.empty()) return;
    const Load debris(plan,s);
    const auto walls=parcel::walls(debris.base,p.outline,0);
    const float foot=std::min(-.36f,p.footing-p.base-.12f);
    const auto placed=[&](glm::vec3 q) {
        const auto at=p.centre+glm::vec2(p.forward.y,-p.forward.x)*q.x+p.forward*q.z;
        return glm::vec3(at.x,p.base+q.y,at.y);
    };
    if (mesh) mesh->windowId=0;
    for (int face=0;face<walls.count;++face) {
        if (p.partyWalls&(1u<<face)) continue;
        const auto& wall=walls[face];
        const int n=std::clamp(int(std::ceil(wall.width/1.16f)),3,64);
        const auto section=[&](int i) {
            const float x=wall.width*i/n;
            float amount=debris.at(wall,x);
            auto direction=wall.frame.out;
            auto seed=rng::hash(p.seed,0xFADA,face,i);
            if (i==0 || i==n) {
                // Both faces share the exact same corner and diagonal seam.
                const int other=(face+(i==0 ? walls.count-1 : 1))%walls.count;
                if (p.partyWalls&(1u<<other)) amount=0;
                else {
                    amount+=debris.at(walls[other],i==0 ? walls[other].width : 0.f);
                    seed=rng::hash(p.seed,0xC4A,i==0 ? face : other);
                    // Both walls reach the same bisector. Cap an acute
                    // corner so its debris cannot stretch across the street.
                    const auto n=walls[other].frame.out;
                    const float cosine=glm::dot(direction,n);
                    direction=(direction+n)/std::max(1.f+cosine,.66f*glm::length(direction+n));
                }
            }
            auto ridge=profile(wall.frame,x,direction,amount,foot,seed);
            if (land) {
                // A podium can be a metre above the downhill pavement. Drape
                // the toe into the actual ground instead of leaving a curb.
                for (int j=0;j<=4;++j) {
                    const auto q=placed(ridge.row[j]);
                    const float grade=float(land->ground(origin+glm::dvec2(q.x,q.z)))-p.base;
                    ridge.row[j].y+=grade*(j<=1 ? .45f : j==2 ? .72f : 1.f);
                    if (j==4) ridge.grade=grade;
                }
                ridge.row[5].y=std::min(foot,ridge.row[4].y-.5f);
            }
            return ridge;
        };
        auto a=section(0);
        for (int i=1;i<=n;++i) {
            const auto b=section(i);
            if (a.height>0 || b.height>0) {
                const auto seed=rng::hash(p.seed,0x5C47,face,i);
                Rng r(seed);
                const auto tri=[&](glm::vec3 u,glm::vec3 v,glm::vec3 w) {
                    if (collision) for (auto q:{u,v,w}) collision->triangles.push_back(placed(q));
                    if (!mesh) return;
                    mesh->surface=concrete;
                    mesh->surface.tint*=r.uniform(.43f,.93f);
                    mesh->tri(u,v,w,{u.x,u.z+u.y},{v.x,v.z+v.y},{w.x,w.z+w.y});
                };
                for (int j=0;j<5;++j) {
                    tri(a.row[j],a.row[j+1],b.row[j]);
                    tri(b.row[j],a.row[j+1],b.row[j+1]);
                }
                if (mesh) fragments(*mesh,a,b,lod,seed);
            }
            a=b;
        }
    }
}

} // namespace gen
