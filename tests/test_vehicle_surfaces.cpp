#include "gen/car.hpp"
#include "mesh.hpp"
#include "surface_audit.hpp"

#include <doctest.h>
#include <sstream>

namespace {
using M=gen::Model;
using surface_audit::Point;
using surface_audit::inspect;
using Mesh=std::vector<Vertex>;

Mesh assembled(M model,bool cabin,bool cockpit=false,float steer=0.f) {
    auto parts=gen::carParts(model,cabin,cockpit);
    Mesh mesh=std::move(parts.body);
    const auto append=[&](const Mesh& part,glm::mat4 pose) {
        for (auto v:part) {
            v.pos=glm::vec3(pose*glm::vec4(v.pos,1.f));
            mesh.push_back(v);
        }
    };
    const bool trailer=model==M::FreightTrailer;
    if (!trailer) {
        append(parts.steering,gen::carSteeringFrame(model,steer));
        for (int i=0;i<2;++i) append(parts.doors[i],gen::carDoorFrame(model,i,0.f));
    }
    const auto wheels=gen::carWheel(model);
    const auto spec=gen::carSpec(model);
    for (float side:{-1.f,1.f}) for (float axle:{-.5f,.5f}) {
        glm::mat4 pose(1.f);
        pose[0].x=pose[2].z=side;
        pose[3]={side*spec.track,spec.wheelR,axle*spec.wheelbase-(trailer?4.25f:0.f),1.f};
        append(wheels,pose);
    }
    return mesh;
}

void audit(const Mesh& mesh,std::span<const Point> eyes,const char* variant,int lod=0) {
    REQUIRE_FALSE(mesh.empty());
    const auto hits=inspect(mesh,eyes);
    std::ostringstream message;
    if (!hits.empty()) {
        message<<variant<<" LOD "<<lod<<", "<<hits.size()<<" candidate overlaps";
        for (std::size_t k=0;k<std::min<std::size_t>(6,hits.size());++k) {
            const auto& hit=hits[k];
            const auto eye=eyes[hit.view],p=hit.centre;
            message<<"\n  triangles "<<hit.first<<"/"<<hit.second
                   <<" materials "<<mesh[3*hit.first].material<<"/"<<mesh[3*hit.second].material
                   <<" at ("<<p.x<<", "<<p.y<<", "<<p.z<<") from ("<<eye.x<<", "<<eye.y<<", "<<eye.z
                   <<"), gap "<<1e3*hit.gap<<" mm, area "<<1e4*hit.area<<" cm²";
        }
    }
    CHECK_MESSAGE(hits.empty(),message.str());
}
}

TEST_CASE("vehicle surface audit detects projected overlap, clearance and occlusion") {
    Mesh mesh;
    MeshBuilder m(mesh);
    const std::array front{Point{.5,.5,2}};
    const std::array back{Point{.5,.5,-2}};
    m.face({},{{0,0},{1,1}});
    m.face({},{{1,0},{2,1}});
    CHECK(inspect(mesh).empty()); // Shared edges, no area.
    m.face({},{{.25f,.25f},{.75f,.75f}},.001f);
    const auto hits=inspect(mesh,front);
    REQUIRE(hits.size()==2);
    CHECK(hits[0].gap==doctest::Approx(.001));
    CHECK(hits[0].area+hits[1].area==doctest::Approx(.25));
    CHECK(inspect(mesh,back).empty());
    CHECK(inspect(mesh,front,{.gap=.0005}).empty());
    m.surface={Material::CarGlass};
    m.face({},{{0,0},{1,1}},.1f);
    CHECK(inspect(mesh,front).size()==2);
    m.surface={Material::TrimPaint};
    m.face({},{{0,0},{1,1}},.2f);
    CHECK(inspect(mesh,front).empty());
    CHECK(inspect(mesh).size()==2);
}

TEST_CASE("vehicle surface audit clips oblique triangles and rejects crossing sheets") {
    Mesh mesh;
    MeshBuilder m(mesh);
    const Frame f{{1,1,1},{.8f,0,.6f},{0,1,0},{-.6f,0,.8f}};
    m.face(f,{{0,0},{1,1}});
    m.face(f,{{0,0},{1,1}});
    CHECK(inspect(mesh).size()==2);
    // Opposite winding cannot compete under back-face culling.
    for (int i:{6,9}) std::swap(mesh[i],mesh[i+1]);
    CHECK(inspect(mesh).empty());
    mesh.resize(6);
    auto tilted=f;
    tilted.right+=f.out*.0008f;
    m.face(tilted,{{0,0},{1,1}});
    CHECK(inspect(mesh).size()==2);
    mesh.resize(6);
    tilted.right+=f.out*.1f;
    m.face(tilted,{{0,0},{1,1}});
    CHECK(inspect(mesh).empty());
}

TEST_CASE("vehicle surface audit catches a duplicate skin on a generated trailer door") {
    auto mesh=assembled(M::FreightTrailer,true);
    const std::array eyes{Point{0,1.64,-13},Point{-18,5,-13.8}};
    const Point target{.54,2.77,-7};
    const auto sorted=surface_audit::prepare(mesh);
    const auto door=std::find_if(sorted.begin(),sorted.end(),[&](const auto& t){
        return t.normal.z<-.99 && t.lo.z<-6.75 && t.lo.y<target.y && t.hi.y>target.y &&
               t.lo.x<target.x && t.hi.x>target.x;
    });
    REQUIRE(door!=sorted.end());
    const auto first=mesh.size()/3;
    for (int i=0;i<3;++i) {
        auto vertex=mesh[3*door->index+i];
        vertex.pos.z-=.001f;
        mesh.push_back(vertex);
    }
    const auto hits=inspect(mesh,eyes);
    REQUIRE_FALSE(hits.empty());
    CHECK(std::max(hits[0].first,hits[0].second)==first);
    CHECK(std::min(hits[0].first,hits[0].second)==door->index);
}

TEST_CASE("vehicle surface audit covers dashboards, truck backs and wheels at every car LOD") {
    int models=0;
    for (int i=0;i<gen::kModelCount;++i) {
        const auto model=M(i);
        if ((!gen::isCar(model) && model!=M::FreightTrailer) || gen::isBike(model)) continue;
        ++models;
        INFO("gen::Model ID "<<i<<" in gen/plants.hpp");
        const auto half=gen::carHalfExtents(model);
        const std::array eyes{Point{0,1.64,-half.z-6.},Point{-18,5,-half.z-7.},Point{10,2,-half.z-8.},
                              Point{-11,1.1,2.1},Point{12,.65,-half.z-.1},Point{11,3,1},
                              Point{0,1.5,half.z+6.},Point{12,8,half.z+6.}};
        if (model!=M::FreightTrailer) {
            const std::array driver{Point(gen::carEye(model))};
            audit(assembled(model,true,true),driver,"cockpit");
            audit(assembled(model,true,true,.56f),driver,"cockpit turning");
        }
        audit(assembled(model,true),eyes,"moving near");
        audit(assembled(model,false),eyes,"moving far");
        for (int lod=0;lod<gen::kPlantLods;++lod)
            audit(gen::carMesh(model,lod),eyes,"parked",lod);
    }
    CHECK(models>=19);
}

TEST_CASE("Saetta cockpit has a rear sightline over the engine cover") {
    for (const auto model:{M::Saetta,M::SaettaSport}) {
        const auto shell=surface_audit::prepare(assembled(model,true,true));
        const Point eye(gen::carEye(model));
        CHECK(surface_audit::clear(shell,eye,eye+Point{0,0,-1.7}));
        CHECK(surface_audit::clear(shell,eye,Point{.74,1.10,-.655}));
    }
}
