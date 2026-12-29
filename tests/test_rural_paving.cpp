#include "gen/cell.hpp"
#include "gen/colliders.hpp"
#include "gen/field_mesh.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/track_approach.hpp"
#include "road_surface.hpp"
#include "rural_surface.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

namespace {

TEST_CASE("rural paving retains winding narrow roads and half of very remote access spurs stay dirt") {
    const auto& plan=plan42();
    const auto& land=plan.island();
    int through=0,unpaved=0,narrow=0,winding=0,remote=0,remoteDirt=0,local=0,localDirt=0;
    for (const auto centre:{land.mainCentre()-land.beachDir()*215000.,
                            land.mainCentre()+land.beachDir()*550000.,
                            land.mainCentre()+land.beachDir()*17000.}) {
        const auto roads=plan.countryRoads(centre-14000.,centre+14000.);
        for (const auto& ref:roads.roads) {
            const auto& r=*ref.road;
            if (r.kind!=town::RoadKind::Collector) continue;
            const auto a=r.pts.front(),b=r.pts.back();
            if (r.deadEnd) {
                // Pruned through roads can also end at a village. Only
                // count the narrower, single-property branches here.
                if (r.width>=5.) continue;
                if (town::remoteAccess(plan,b)) { ++remote; remoteDirt+=r.dirt; }
                else { ++local; localDirt+=r.dirt; }
                CHECK(r.width>3.);
                continue;
            }
            ++through;
            unpaved+=r.dirt;
            if (r.dirt || r.width>=6.) continue;
            ++narrow;
            winding+=std::any_of(r.pts.begin(),r.pts.end(),[&](auto p){
                return town::segmentDistance(p,a,b)>15.;
            });
        }
    }
    MESSAGE(unpaved," dirt of ",through," through roads, ",winding," winding of ",narrow,
            " narrow paved roads, ",remoteDirt," dirt of ",remote," remote spurs, ",localDirt," of ",local," local");
    CHECK(through>100);
    CHECK(unpaved>5);
    CHECK(unpaved*5<through);
    CHECK(narrow>35);
    CHECK(winding>.7*narrow);
    CHECK(remote>=12);
    CHECK(remoteDirt>=.25*remote);
    CHECK(remoteDirt<=.75*remote);
}

float surface(const std::vector<Vertex>& v,Material material,glm::dvec2 pos) {
    const auto flat=[](glm::vec3 p){return glm::dvec2(p.x,p.z);};
    const auto cross=[](auto a,auto b){return a.x*b.y-a.y*b.x;};
    float top=-1.e6f;
    for (std::size_t k=0;k<v.size();k+=3) {
        if (v[k].material!=std::uint32_t(material)) continue;
        const auto a=v[k].pos,b=v[k+1].pos,c=v[k+2].pos;
        const auto u=flat(b-a),w=flat(c-a),p=pos-flat(a);
        const double area=cross(u,w);
        if (std::abs(area)<1.e-9) continue;
        const double x=cross(p,w)/area,y=cross(u,p)/area;
        if (x>=-.0001 && y>=-.0001 && x+y<=1.0001)
            top=std::max(top,float(a.y+x*(b.y-a.y)+y*(c.y-a.y)));
    }
    return top;
}

TEST_CASE("farm access ramps reach higher carriageways with the same pavement for rendering, grip and contact") {
    const auto& plan=plan42();
    int local=0,remote=0,localDirt=0,remoteDirt=0;
    std::array<bool,2> checked{};
    for (const auto& track:plan.tracks()) {
        const bool dirt=town::dirtTrack(plan,track);
        if (town::remoteAccess(plan,track.pts.front())) {++remote; remoteDirt+=dirt;}
        else {++local; localDirt+=dirt;}
        if (checked[dirt]) continue;
        const auto gate=track.pts.back(), prior=track.pts[track.pts.size()-2];
        if (glm::distance(prior,gate)<45. || plan.metro().tile(town::layoutAt(gate))) continue;
        const auto cell=grid::cellAt(gate.x,gate.y);
        const auto origin=grid::cellOrigin(cell),p=gate-origin;
        if (glm::any(glm::greaterThan(glm::abs(p-128.),glm::dvec2(80.)))) continue;
        const gen::TrackApproach ramp(plan,gate,origin);
        if (!ramp.road || !ramp.road->grade || ramp.road->sidewalk>0.) continue;
        const auto toward=glm::normalize(prior-gate);
        if (std::abs(glm::dot(toward,ramp.axis))>.45) continue;
        const double rise=ramp.road->gradeAt(ramp.arc)-plan.island().ground(gate);
        if (rise<.6 || rise>1.8) continue;
        const auto grip=gate+toward*30.;
        CAPTURE(gate.x); CAPTURE(gate.y); CAPTURE(dirt);
        MESSAGE("gate ",gate.x," ",gate.y," rise ",rise," dirt ",dirt);
        const auto material=dirt ? Material::DirtTrack : Material::Asphalt;
        for (int lod:{0,1,2}) {
            std::vector<Vertex> ground,trackMesh;
            gen::TerrainSurface mesh(ground,gen::terrainQuads(lod),grid::kCellSize);
            gen::addTerrain(ground,plan.island(),cell,lod,nullptr,&mesh);
            gen::addTracks(trackMesh,plan,cell,lod,mesh);
            const auto contact=surface(trackMesh,material,p+toward*.15);
            CHECK(std::abs(contact-ramp.height(gate,0.,lod))<.055);
            if (lod) continue;
            const auto triangles=gen::collisionSurface(plan,cell,gen::planCell(plan,cell));
            REQUIRE(triangles.size()>=ground.size()+trackMesh.size());
            CHECK(std::equal(trackMesh.begin(),trackMesh.end(),triangles.begin()+ground.size(),
                             [](const Vertex& v,glm::vec3 p){return v.pos==p;}));
            CHECK(town::pavedForDriving(plan,{grip.x,plan.island().ground(grip),grip.y})!=dirt);
        }
        checked[dirt]=true;
    }
    MESSAGE(localDirt," dirt of ",local," local farm tracks, ",remoteDirt," of ",remote," remote");
    CHECK(checked[0]);
    CHECK(checked[1]);
    CHECK(local>200);
    CHECK(localDirt>local*.09);
    CHECK(localDirt<local*.20);
    CHECK(remote>100);
    CHECK(remoteDirt>remote*.38);
    CHECK(remoteDirt<remote*.62);
}

}
