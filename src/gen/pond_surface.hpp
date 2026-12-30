#pragma once

#include "gen/terrain_drape.hpp"
#include "gen/plant_parts.hpp"
#include "gen/pond_margin.hpp"
#include "plan.hpp"
#include <numbers>

namespace gen {

inline glm::dvec2 isletShore(const terrain::Pond& lake,glm::dvec2 dir,double cover) {
    const auto o=lake.islandCentre();
    double lo=0.,hi=lake.islet*1.5;
    for (int j=0;j<9;++j) {
        const double mid=.5*(lo+hi);
        if (lake.inland(o+dir*mid)>cover) lo=mid;
        else hi=mid;
    }
    return o+dir*lo;
}

inline void addPondStones(std::vector<Vertex>& out,const town::Plan& plan,grid::CellCoord cell,int lod) {
    const auto& land=plan.island();
    const auto origin=grid::cellOrigin(cell);
    const auto dress=[&](const terrain::Pond& lake) {
        if (!lod && !land.desert()) {
            MeshBuilder m(out);
            margin::patches(lake,land.seed(),cell,[&](auto p,bool pads,Rng& r) {
                if (!pads || land.ground(p)>lake.surface-.04f) return;
                const auto q=p-origin;
                margin::lily(m,{float(q.x),lake.surface+r.uniform(.018f,.033f),float(q.y)},r);
            });
        }
        Rng random(rng::hash(land.seed(),0x501D,int(lake.centre.x),int(lake.centre.y)));
        const int patches=random.range(3,6)+int(lake.half.x/28.);
        for (int j=0;j<patches;++j) {
            const double arc=random.uniform(0.f,6.2831853f);
            const auto local=glm::dvec2(std::cos(arc),std::sin(arc));
            const bool inner=lake.islet>0. && j%3==0;
            const auto bank=inner ? isletShore(lake,local,0.) : lake.edge(local);
            const auto radial=inner ? local : glm::normalize(bank-lake.centre);
            const auto tangent=glm::dvec2(-radial.y,radial.x);
            const int count=random.range(3,8);
            for (int k=0;k<count;++k) {
                Rng rock(random.next()); // independent of cell ownership
                const auto p=bank+radial*double(rock.uniform(-.7f,1.3f))+tangent*double(rock.uniform(-2.8f,2.8f));
                if (grid::cellAt(p.x,p.y)!=cell) continue;
                const auto q=p-origin;
                const float scale=rock.uniform(.23f,k==0 ? (inner ? 1.73f : 1.05f) : .63f);
                const glm::vec3 centre(float(q.x),float(land.ground(p))-.08f,float(q.y));
                const auto tint=rock.uniform(.61f,.94f)*glm::vec3(1.f,.96f,.89f);
                plant::blob(out,centre,scale*glm::vec3(1.f,.66f,.84f),0,.22f,rock,centre,{Material::Rock,tint});
            }
        }
    };
    for (const auto i:land.ponds().near(origin+grid::kCellSize*.5)) {
        const auto& lake=land.ponds().all()[i];
        if (glm::distance(lake.centre,glm::clamp(lake.centre,origin,origin+grid::kCellSize))>lake.reach()) continue;
        const auto& paths=plan.waterfronts();
        if (std::ranges::any_of(paths.in(cell),[&](unsigned j){
            const auto* walk=paths.find(plan,j);
            return walk && walk->pond==i;
        })) continue;
        dress(lake);
    }
    if (const auto* field=land.ponds().field()) field->visit(land,origin,grid::kCellSize,dress);
}

inline void addPondSurface(std::vector<Vertex>& out,const terrain::Ponds& ponds,glm::dvec2 origin,double size) {
    if (size>8192.) return;
    const auto draw=[&](const terrain::Pond& lake) {
        const auto centre=lake.centre-origin;
        const double r=lake.reach();
        if (glm::any(glm::lessThan(centre,glm::dvec2(-r))) ||
            glm::any(glm::greaterThan(centre,glm::dvec2(size+r))) ||
            (size>2048. && lake.half.x<64.)) return;
        const auto vertex=[&](glm::dvec2 p) {
            const float depth=float(lake.depthAt(lake.bank(origin+p)));
            return Vertex{{float(p.x),lake.surface,float(p.y)},{0,1,0},{depth,0},
                          {1,1,1},std::uint32_t(Material::LakeWater),0};
        };
        // Same outline on either side of every cell seam. Extend the fan
        // just under the dry bank to cover interpolated terrain triangles.
        const int steps=lake.half.x>=490. ? 256 : lake.half.x>=180. ? 96 : size>grid::kCellSize ? 24 : (lake.half.x<66. ? 48 : 72);
        const auto point=[&](int i) {
            const double a=i*(2.*std::numbers::pi/steps);
            return centre+(lake.edge({std::cos(a),std::sin(a)})-lake.centre)*(1.+1.8/lake.half.y);
        };
        const glm::dvec2 corners[]={{0,0},{size,0},{size,size},{0,size}};
        const bool whole=glm::all(glm::greaterThanEqual(centre,glm::dvec2(r))) &&
                         glm::all(glm::lessThanEqual(centre,glm::dvec2(size-r)));
        const auto polygon=[&](std::vector<glm::dvec2> face) {
            if (!whole) for (int e=0;e<4 && face.size()>=3;++e)
                face=drape::clip(face,corners[e],corners[(e+1)%4],1.);
            for (std::size_t k=2;k<face.size();++k) {
                if (drape::cross(face[k-1]-face[0],face[k]-face[0])>=-1.e-6) continue;
                out.insert(out.end(),{vertex(face[0]),vertex(face[k-1]),vertex(face[k])});
            }
        };
        // Build an annulus around the dry island, with extra soundings
        // near each bank to keep long triangles from streaking the shallows.
        const auto inner=[&](glm::dvec2 edge) {
            if (!lake.islet) return centre;
            return isletShore(lake,glm::normalize(origin+edge-lake.islandCentre()),1.8)-origin;
        };
        auto prev=point(0),last=inner(prev);
        for (int i=1;i<=steps;++i) {
            const auto next=point(i);
            if (lake.islet>0.) {
                const auto bank=inner(next);
                auto a=last,b=bank;
                for (double t:{.075,.24,.5,.76,.925,1.}) {
                    const auto c=glm::mix(bank,next,t),d=glm::mix(last,prev,t);
                    const auto lo=glm::min(glm::min(a,b),glm::min(c,d));
                    const auto hi=glm::max(glm::max(a,b),glm::max(c,d));
                    if (hi.x>=0. && hi.y>=0. && lo.x<=size && lo.y<=size) polygon({a,b,c,d});
                    a=d;
                    b=c;
                }
                last=bank;
            } else if (size>1024.) {
                polygon({centre,next,prev});
            } else {
                // Add two contours and a narrow, wet lip. A single
                // centre fan gives the whole margin a linear depth
                // gradient even on broad, shallow lakes.
                auto a=glm::mix(centre,prev,.54),b=glm::mix(centre,next,.54);
                polygon({centre,b,a});
                for (double t:{.835,.955,1.}) {
                    const auto c=glm::mix(centre,next,t),d=glm::mix(centre,prev,t);
                    const auto lo=glm::min(glm::min(a,b),glm::min(c,d));
                    const auto hi=glm::max(glm::max(a,b),glm::max(c,d));
                    if (hi.x>=0. && hi.y>=0. && lo.x<=size && lo.y<=size) polygon({a,b,c,d});
                    a=d;
                    b=c;
                }
            }
            prev=next;
        }
    };
    if (size<=grid::kCellSize) {
        for (const auto i:ponds.near(origin+size*.5)) draw(ponds.all()[i]);
    } else for (const auto& pond:ponds.all()) draw(pond);
}

} // namespace gen
