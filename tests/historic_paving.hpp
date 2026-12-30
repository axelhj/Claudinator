#pragma once

#include "gen/historic_paving.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>
#include <array>
#include <optional>

namespace historic_test {

using P=glm::dvec2;
inline constexpr P origin{-144495.,331479.};
inline double height(P d) { return 12.+.031*d.x-.04*d.y; }

// Interpolate the actual paving triangles. The two plot owners have
// different step counts and the joint crosses a streaming boundary.
inline std::optional<glm::dvec3> sample(const std::vector<Vertex>& mesh,P p,
                                               Material material=Material::Paving) {
    for (std::size_t k=0;k<mesh.size();k+=3) {
        const auto& a=mesh[k];
        if (a.material!=unsigned(material)) continue;
        const auto& b=mesh[k+1];
        const auto& c=mesh[k+2];
        const P x(a.pos.x,a.pos.z),u=P(b.pos.x,b.pos.z)-x,v=P(c.pos.x,c.pos.z)-x;
        const double det=gen::drape::cross(u,v);
        if (std::abs(det)<1.e-9) continue;
        const double i=gen::drape::cross(p-x,v)/det,j=gen::drape::cross(u,p-x)/det;
        if (std::min({i,j,1.-i-j}) < -1.e-5) continue;
        const auto q=[](const Vertex& v) { return glm::dvec3(v.pos.y,v.uv.x,v.uv.y); };
        return (1.-i-j)*q(a)+i*q(b)+j*q(c);
    }
    return {};
}

inline void check(int lod,double angle) {
    using namespace gen;
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,P p){ return height(p-origin); });
    town::RoadNet net;
    const P axis(std::cos(angle),std::sin(angle)),front(-axis.y,axis.x);
    const P join(-.374,23.61),road=join+origin+3.99*front;
    net.roads.push_back({town::RoadKind::Street,5.08,1.45,3,false,{road-34.*axis,road+34.*axis}});
    town::RoadView view;
    view.roads.push_back({&net.roads[0],0});
    constexpr double extent=48.;
    std::array<std::vector<Vertex>,2> halves;
    constexpr double width=11.6,edge=8.4;
    for (int j=0;j<2;++j) {
        const P offset(j ? 0. : -extent,0.);
        std::vector<Vertex> ground;
        const int n=lod ? 6 : 12;
        TerrainSurface surface(ground,n,extent);
        const auto v=[&](int a,int b) {
            const auto p=P(a,b)*surface.step;
            return Vertex{{float(p.x),float(height(p+offset)),float(p.y)},{0,1,0},{},{1,1,1},0,0};
        };
        for (int z=0;z<n;++z) for (int x=0;x<n;++x) {
            surface.quadOffsets.push_back(ground.size());
            ground.insert(ground.end(),{v(x,z),v(x,z+1),v(x+1,z+1),v(x,z),v(x+1,z+1),v(x+1,z)});
        }
        surface.quadOffsets.push_back(ground.size());
        stone::StairAprons aprons;
        stone::HistoricPaving pavement(land,origin+offset,lod,net,view);
        for (const int side:{-1,1}) {
            Placement p;
            p.stone=side<0 ? StoneHouse::Limestone : StoneHouse::Brownstone;
            p.partyWalls=side<0 ? 2 : 8;
            p.forward=p.walk.front=front;
            p.walk.gate={0,8};
            p.walk.verge=.48f;
            p.walk.mouth=p.walk.width=1.46f;
            p.footprint={{-5.8f,-7.f},{5.8f,6.02f}};
            p.entry.count=side<0 ? 1 : 5;
            p.entry.start={.07f,-.131f,6.02f};
            p.entry.rise=.169f;
            const auto centre=join+axis*(side*width*.5)-front*edge;
            p.centre=glm::vec2(centre-offset);
            const auto foot=centre+.07*axis+front*(6.02+.3*p.entry.count);
            p.base=float(height(foot)+.16)-p.entry.step(p.entry.count-1).max.y;
            REQUIRE(pavement.draw(halves[j],surface,P(p.centre),p,&aprons));
            CHECK(aprons.patches.size()==(side>0 ? 1u : 0u));
            if ((side>0)==(j==1)) {
                const auto hit=sample(halves[j],foot-offset);
                REQUIRE(hit);
                const double tread=p.base+p.entry.step(p.entry.count-1).max.y;
                CHECK(hit->x>height(foot));
                CHECK(hit->x<tread);
                const auto lip=join+axis*(side*width*.5);
                const auto meet=sample(halves[j],lip-offset);
                REQUIRE(meet);
                const auto publicWalk=town::roadHeight(land,lip+origin)+kKerbHeight+roadparts::roadLodLift(lod);
                CHECK(std::abs(meet->x-publicWalk)<.022);
            }
            p.rowFloors=5;
            CHECK_FALSE(stone::HistoricPaving::applies(p));
            p.rowFloors=0;
            p.stone=StoneHouse::None;
            CHECK_FALSE(stone::HistoricPaving::applies(p));
        }
        // A bank behind the walk can rise above the last tread. Subtract
        // only that contact area. Preserve the kerb and the rest of the run.
        std::vector<Vertex> street;
        roadparts::Ctx context{land,{},origin+offset,lod,MeshBuilder(street)};
        const auto centre=join+origin+axis*(width*.5+.07);
        const auto a=centre-axis*4.,b=centre+axis*4.;
        const auto h=[&](P v) { return town::roadHeight(land,v)+kKerbHeight+context.lodLift(); };
        roadparts::bank(context,a,b,h(a),h(b),a-front*1.6,b-front*1.6);
        REQUIRE(street.size()==6);
        for (auto& vertex:street)
            if (glm::dot(P(vertex.pos.x,vertex.pos.z)-join+offset,axis)>width*.5)
                vertex.pos.y+=1.35f;
        for (std::size_t k=0;k<street.size();k+=3) {
            const auto normal=glm::normalize(mesh_checks::triCross(street[k],street[k+1],street[k+2]));
            for (int i=0;i<3;++i) street[k+i].normal=normal;
        }
        // Coincident copies are sentinels. Both upright kerbs and paving
        // must be excluded from this second round of bank clipping.
        const auto bank=street;
        for (auto material:{Material::Kerb,Material::Paving}) for (auto v:bank) {
            v.material=unsigned(material);
            street.push_back(v);
        }
        aprons.apply(street,0);
        mesh_checks::checkValid(street);
        for (const double x:{-3.,-1.29,-1.23,0.,1.23,1.29,3.}) for (const double d:{.025,.84,1.56}) {
            const auto v=centre-origin-offset+axis*x-front*d;
            CHECK(sample(street,v,Material::Kerb));
            CHECK(sample(street,v,Material::Paving));
            CHECK(bool(sample(street,v,Material::Ground))==(std::abs(x)>1.25));
        }
        mesh_checks::checkValid(halves[j]);
        CHECK(halves[j].size()<750);
        int bad=0;
        for (const auto& a:halves[j]) if (a.material==unsigned(Material::Paving))
            bad+=a.normal.y<.65f || a.windowId!=0x53510002u;
        CHECK(bad==0);
    }
    const auto at=[&](P q) {
        return q.x>=0 ? sample(halves[1],q) : sample(halves[0],q+P(extent,0));
    };
    for (double gap:{.051,.419,.839,1.181,1.755,2.34}) {
        const auto p=join-front*gap;
        const auto a=at(p-.001*axis),b=at(p+.001*axis);
        REQUIRE(a);
        REQUIRE(b);
        CHECK(glm::distance(*a,*b)<.005);
        const auto line=p-axis*(p.x/axis.x);
        const auto l=at(line-P(.001,0)),r=at(line+P(.001,0));
        REQUIRE(l);
        REQUIRE(r);
        CHECK(glm::distance(*l,*r)<.005);
    }
}

} // namespace historic_test

TEST_CASE("historic: wettable stone paving joins across plots and cells and clears the final step") {
    for (int lod:{0,1}) for (double angle:{.48,-.41}) {
        CAPTURE(lod);
        CAPTURE(angle);
        historic_test::check(lod,angle);
    }
}
