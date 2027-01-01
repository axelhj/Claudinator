#include "gen/quarry_mesh.hpp"

#include "gen/dirt_surface.hpp"
#include "gen/quarry_works.hpp"
#include "gen/road_parts.hpp"
#include "gen/terrain_drape.hpp"
#include "mesh.hpp"
#include "noise.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

using Point=glm::dvec2;
using Site=terrain::Quarry;

glm::vec2 blendAt(const Site& q,Point world,double height) {
    const auto sample=q.surface(world,height);
    if (sample.exposed<=0.f) return {};
    const auto local=q.local(world);
    const auto floor=1.-glm::smoothstep(.2,2.4,height-q.floor());
    const auto apron=1.-glm::smoothstep(-7.,6.,local.y+q.radius);
    return {sample.exposed,std::max({sample.track,float(floor),float(apron)})};
}

void stone(std::vector<Vertex>& out,const Site& q,Point origin,const TerrainSurface& ground) {
    const auto centre=glm::vec2(q.centre-origin);
    const auto reach=float(q.reach()+2.*ground.step);
    // Shared corners have identical coverage, including across chunk
    // seams. Cache the regular grid and sample extra stitch points once.
    std::vector<glm::vec2> masks(std::size_t(ground.n+1)*(ground.n+1),glm::vec2(-1.f));
    const auto mask=[&](glm::vec3 p) {
        const Point local(p.x,p.z),index=local/ground.step;
        if (glm::any(glm::notEqual(index,glm::floor(index))))
            return blendAt(q,origin+local,p.y);
        auto& m=masks[std::size_t(index.y)*(ground.n+1)+std::size_t(index.x)];
        if (m.x<0.f) m=blendAt(q,origin+local,p.y);
        return m;
    };
    for (std::size_t i=0;i<ground.quadOffsets.back();i+=3) {
        auto* v=out.data()+i;
        if (v->material!=std::uint32_t(Material::Ground)) continue;
        const auto delta=glm::vec2(v->pos.x,v->pos.z)-centre;
        if (glm::dot(delta,delta)>reach*reach) continue;
        const auto a=mask(v[0].pos),b=mask(v[1].pos),c=mask(v[2].pos);
        if (a.x+b.x+c.x<=0.f) continue;
        v[0].uv=a;
        v[1].uv=b;
        v[2].uv=c;
        // Whole faces of exposed aggregate can skip the underlying
        // turf shader. The mixed edge always evaluates both materials.
        const auto id=std::min({a.x,b.x,c.x})==1.f ? kQuarryCore : kQuarryGround;
        for (int j=0;j<3;++j) v[j].windowId=id;
    }
}

// Drape the two worn lanes on the actual terrain triangles. Their UVs
// follow distance around the helix, including across streaming borders.
void haul(std::vector<Vertex>& out,const Site& q,Point origin,const TerrainSurface& ground,int lod,bool collision) {
    std::vector<Point> path;
    const auto gate=q.gate()-origin;
    for (double d:{q.shoulder-.09,q.shoulder+7.,q.shoulder+19.})
        path.push_back(gate+q.inward*d);
    if (!collision) {
        const int steps=lod==0 ? 14 : 9;
        for (int i=0;i<steps;++i) path.push_back(q.bend(double(i)/steps)-origin);
        for (int i=0;i<=steps*8;++i) path.push_back(q.ramp(double(i)/(steps*8))-origin);
    }
    const auto lateral=[&](std::size_t i) {
        auto along=path[std::min(path.size()-1,i+1)]-path[i ? i-1 : 0];
        if (!i || i==3) along=q.inward;
        return glm::normalize(Point(along.y,-along.x));
    };
    constexpr double width=5.1;
    const auto edge=[&](std::size_t i){return lateral(i)*(width+(i==0 ? 4. : 0.));};
    const double extent=ground.n*ground.step;
    double arc=0.;
    for (std::size_t i=1;i<path.size();++i) {
        const auto a=path[i-1],b=path[i];
        const double length=glm::distance(a,b),start=arc;
        arc+=length;
        if (glm::any(glm::greaterThan(glm::min(a,b),Point(extent+10.))) ||
            glm::any(glm::lessThan(glm::max(a,b),Point(-10.)))) continue;
        const auto lo=edge(i-1),hi=edge(i),axis=(b-a)/length;
        drape::polygon(out,ground,{a-lo,b-hi,b+hi,a+lo},lod>=2 ? .075 : .026,[&](Point p,double y,glm::vec3 n) {
            const double t=glm::clamp(glm::dot(p-a,axis)/length,0.,1.);
            const double across=glm::dot(p-glm::mix(a,b,t),glm::normalize(glm::mix(lo,hi,t)));
            const double along=start+length*t;
            if (along<14.) {
                // Pick up the lip of the public road at the quarry gate.
                const double lip=q.top+.22+(lod<3 ? roadparts::roadLodLift(lod) : 0.);
                const double ramp=glm::mix(lip,q.top+.026,glm::smoothstep(0.,14.,along));
                y=glm::max(y,ramp);
            }
            const auto tint=glm::vec3(.96f,.99f,1.15f)*(.93f+.13f*float(noise::gradient(q.seed,(p-gate)/21.)));
            return Vertex{{float(p.x),float(y),float(p.y)},n,{float(across),float(along)},tint,
                          std::uint32_t(Material::DirtTrack),dirt::kStrip|510u};
        });
    }
}
}

void addQuarry(std::vector<Vertex>& out,const Site& q,Point origin,const TerrainSurface& ground,int lod,bool collision) {
    if (ground.quadOffsets.empty()) return;
    if (!collision) stone(out,q,origin,ground);
    if (lod<=3) haul(out,q,origin,ground,lod,collision);
    const double size=ground.n*ground.step;
    const auto inside=[&](Point p) {
        return glm::all(glm::greaterThanEqual(p,origin)) && glm::all(glm::lessThan(p,origin+size));
    };
    // Each group has one owning cell. Keep all transformations relative
    // to that cell until the final float conversion.
    const auto group=[&](Point anchor,double h,auto build) {
        if (!inside(anchor)) return;
        const auto first=out.size();
        quarry::Works works{MeshBuilder(out),lod,collision};
        build(works);
        const auto r=q.right();
        const glm::mat3 basis(glm::vec3(r.x,0,r.y),glm::vec3(0,1,0),glm::vec3(q.inward.x,0,q.inward.y));
        const glm::vec3 shift(anchor.x-origin.x,h,anchor.y-origin.y);
        for (auto k=first;k<out.size();++k) {
            auto& v=out[k];
            v.pos=shift+basis*v.pos;
            v.normal=basis*v.normal;
        }
    };
    group(q.world({35.,-q.radius-37.}),q.top,[&](auto& yard){yard.plant(q.seed);});
    group(q.centre,q.floor(),[&](auto& pit){pit.stock(q.seed);});
    // A long working face needs more stock space. Run short banks
    // of aggregate parallel to the cuts, leaving the loader, haul
    // lane and turning space on the floor clear. Each heap has one
    // owner for rendering and collision, even across a cell boundary.
    if (q.largeWedge()) {
        Rng supply(rng::hash(q.seed,0x941b));
        const int count=int(q.radius/92.);
        for (int face:{-1,0,1}) {
            const double start=supply.uniform(-.34f,-.08f);
            const bool sand=face==1;
            for (int i=0;i<count;++i) {
                const double t=double(i)/count;
                const double inset=supply.uniform(.096f,.14f);
                const double z=start+.42*t;
                const auto p=face==0 ? Point(-.21+.4*t,.39-inset) :
                    Point(face*(.49-.34*z-inset),z);
                const float radius=supply.uniform(12.f,23.f);
                const auto seed=supply.next();
                group(q.world(p*q.radius),q.floor(),[&](auto& works){
                    works.pile({0,0,0},radius,radius*(sand ? .56f : .65f),sand,seed);
                });
            }
        }
    }
    if (lod<2 && !q.hillside) {
        // Mark the drop on the inside of the sweeping bend. Use the same
        // radius-independent grade as the haul road and own each post once.
        const int n=int(std::round(q.sweep*(q.rim()+q.toe())/42.));
        for (int i=1;i<n;++i) {
            const double t=double(i)/n;
            const auto p=q.ramp(t);
            const auto v=glm::normalize(p-q.centre)*6.82;
            const auto post=[](auto& works){works.delineator();};
            group(p-v,q.rampHeight(t),post);
            if (i%3==0) group(p+v,q.rampHeight(t),post);
        }
    }
}

}
