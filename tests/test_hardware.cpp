#include "gen/military.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace {

using enum MilitaryKind;
using Part = gen::MilitaryPart;
constexpr MilitaryKind types[] = {Tank,Transport,Artillery,AntiAir,Quad,Wing};

std::size_t triangles(const gen::MilitaryMeshes& meshes) {
    std::size_t count=0;
    for (const auto& vertices : meshes) count+=vertices.size()/3;
    return count;
}

}

TEST_CASE("military models have closed solid parts and lighter distance meshes for both sides") {
    for (const auto kind : types) {
        CAPTURE(int(kind));
        for (int side : {1,2}) {
            const auto full=gen::militaryMeshes(kind,side,true);
            const auto far=gen::militaryMeshes(kind,side,false);
            CHECK(triangles(far)<triangles(full));
            CHECK(triangles(full)<11000);
            CHECK(triangles(far)<2100);
            for (const auto* mesh : {&full,&far}) {
                const auto& body=(*mesh)[std::size_t(Part::Body)];
                REQUIRE_FALSE(body.empty());
                const auto ground=std::min_element(body.begin(),body.end(),
                    [](const Vertex& a,const Vertex& b){ return a.pos.y<b.pos.y; });
                if (kind!=Quad && kind!=Wing) CHECK(std::abs(ground->pos.y)<.045f);
                for (const auto& part : *mesh) if (!part.empty()) {
                    mesh_checks::checkValid(part,.01f);
                    CHECK(mesh_checks::volume(part)>0.f);
                    CHECK(glm::length(mesh_checks::netArea(part))<.002f);
                }
                const auto pose=gen::militaryPose({kind,{},0,side,0,1});
                for (int i=0; i<pose.count; ++i) {
                    const auto& joint=pose.joints[i];
                    const auto& part=(*mesh)[std::size_t(joint.part)];
                    REQUIRE_FALSE(part.empty());
                    float radius=0.f;
                    for (const auto& v : part)
                        radius=std::max(radius,glm::length(glm::vec3(joint.transform*glm::vec4(v.pos,1))));
                    const bool drone=kind==Quad || kind==Wing;
                    CHECK(radius<(drone ? 4.f : 9.f));
                }
            }
        }
    }
}

TEST_CASE("beside a slope, military mounts traverse separately and recoil along the barrel") {
    const auto normal=glm::normalize(glm::vec3(.11f,1,.21f));
    for (auto kind : {Tank,Artillery,AntiAir}) {
        MilitaryDraw unit{kind,{1000204.07,0,855600.11},.528f,1,.62f,0,0,normal};
        const auto idle=gen::militaryPose(unit);
        unit.firing=1.f;
        const auto firing=gen::militaryPose(unit);
        REQUIRE(idle.count==3);
        REQUIRE(firing.count==4);
        CHECK(firing.joints[3].part==Part::Flash);
        const auto body=firing.joints[0].transform;
        CHECK(glm::vec3(body[1])==normal);
        CHECK(glm::determinant(body)==doctest::Approx(1.f));
        const auto mount=firing.joints[1].transform;
        CHECK(glm::dot(body[2],mount[2])==doctest::Approx(std::cos(unit.aim)));
        const auto gun=firing.joints[2].transform;
        CHECK(glm::dot(idle.joints[2].transform[3]-gun[3],gun[2])>.09f);
        const auto muzzle=firing.joints[3].transform[3];
        CHECK(glm::dot(muzzle-gun[3],gun[2])>2.f);
        CHECK(glm::dot(muzzle-gun[3],gun[0])==doctest::Approx(0.f).epsilon(1e-5));
    }
}

TEST_CASE("drones spin blades around their own hubs") {
    for (const auto kind : {Quad,Wing}) {
        MilitaryDraw unit{kind,{},1.21f};
        const auto first=gen::militaryPose(unit);
        unit.phase=.41f;
        const auto next=gen::militaryPose(unit);
        REQUIRE(next.count==(kind==Quad ? 5 : 2));
        for (int i=1; i<next.count; ++i) {
            REQUIRE(next.joints[i].part==Part::Rotor);
            CHECK(first.joints[i].transform[3]==next.joints[i].transform[3]);
            CHECK(first.joints[i].transform[0]!=next.joints[i].transform[0]);
        }
    }
}
