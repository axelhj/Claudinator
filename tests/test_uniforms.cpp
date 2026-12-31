#include "police/uniform.hpp"
#include "police/livery.hpp"
#include "anim/field_kit.hpp"
#include "military_people.hpp"
#include "military_colors.hpp"

#include <doctest.h>

#include <cmath>

TEST_CASE("military uniforms stay outside civilian pools and grip equipment on both detail levels") {
    using namespace military;
    const People people(42);
    const auto rest = anim::humanJoints({});
    std::vector<int> variants;
    std::vector<glm::dvec3> positions;
    std::vector<glm::mat4> joints;
    for (int side : {1,2}) {
        const auto line = variant(side,Role::Infantry);
        CHECK(line >= People::kVariants + People::kGivers);
        CHECK(variant(side,Role::Crew) == line);
        CHECK(people.rig(variant(side,Role::Ops)).vertices.size() > people.rig(line).vertices.size());
        for (auto role : {Role::Infantry,Role::Ops,Role::Drone,Role::Pilot}) {
            const int id = variant(side,role);
            CAPTURE(id);
            REQUIRE(std::size_t(id) < people.rigs().size());
            REQUIRE(std::size_t(id) < people.close().size());
            const auto type = kit::type(id - People::kVariants - People::kGivers);
            const auto& rig = people.rig(id);
            const auto& close = people.close()[std::size_t(id)];
            CHECK(close.size() > rig.vertices.size());
            CHECK(rig.vertices.size() / 3 < 9000);
            for (const auto* mesh : {&rig.vertices,&close}) {
                int woodland = 0, visor = 0, monitor = 0, muzzle = 0, hose = 0;
                bool valid = true, left = false, right = false, chest = false;
                for (const auto& v : *mesh) {
                    if (v.material == Material::Cloth && v.color == stripe(side)) {
                        left |= v.joints.x == anim::bone::UpperArmL;
                        right |= v.joints.x == anim::bone::UpperArmR;
                        chest |= v.joints.x == anim::bone::Chest;
                    }
                    const auto w = v.weights;
                    valid &= std::abs(w.x+w.y+w.z+w.w-1.f) < 1e-4f &&
                             glm::length(v.pos) < 2.f && std::abs(glm::length(v.normal)-1.f) < 1e-3f;
                    for (int k = 0; k < 4; ++k)
                        valid &= int(v.joints[k]) < anim::bone::Count;
                    if (v.material == Material::Cloth && v.pos.y < .8f && v.color.g > .11f) ++woodland;
                    if (v.material == Material::CarPaint && v.joints.x == anim::bone::Head) ++visor;
                    if (v.material == Material::CarPaint && v.joints.x == anim::bone::Chest && role == Role::Drone) ++monitor;
                    if (v.material == Material::Rubber && v.pos.z < -.55f) ++muzzle;
                    if (v.material == Material::Rubber && v.joints.x == anim::bone::Head &&
                        v.joints.y == anim::bone::Chest && w.y > .1f && w.y < .9f) ++hose;
                }
                CHECK(valid);
                CHECK(left);
                CHECK(right);
                CHECK(chest);
                CHECK((woodland > 0) == (side == 2));
                CHECK((visor > 0) == (role != Role::Infantry));
                CHECK((monitor > 0) == (role == Role::Drone));
                CHECK((hose > 0) == (role == Role::Pilot));
                CHECK((muzzle > 0) == (role == Role::Infantry || role == Role::Ops));
            }
            for (bool walking : {true,false}) for (float phase : {0.f,1.3f,3.8f}) {
                const auto n = joints.size();
                const glm::dvec3 feet(360012.01,223,-480010.17);
                append(people,feet,phase,side,role,phase,walking,variants,positions,joints);
                REQUIRE(joints.size() == n + people.joints());
                CHECK(positions.back() == feet);
                CHECK(variants.back() == id);
                CHECK(joints.back() == glm::mat4(0));
                const auto forward = glm::vec3(joints[n] * glm::vec4(0,0,-1,0));
                CHECK(glm::distance(forward,glm::vec3(std::sin(phase),0,std::cos(phase))) < 1e-5f);
                if (role == Role::Pilot) continue;
                for (int hand : {anim::bone::HandL,anim::bone::HandR}) {
                    const glm::vec3 palm = rest[hand] + glm::vec3(0,-.078f,0);
                    const auto target = kit::grip(type,hand == anim::bone::HandR ? 1.f : -1.f);
                    const auto held = joints[n+anim::bone::Chest] * glm::vec4(target,1);
                    const auto posed = joints[n+hand] * glm::vec4(palm,1);
                    CHECK(glm::distance(held,posed) < .001f);
                }
            }
        }
    }
}

TEST_CASE("police: officers have distinct duty clothing and protected equipment at both distances") {
    const People people(42);
    REQUIRE(People::kOfficer>=People::kRiding+People::kRiders);
    REQUIRE(people.rigs().size()==People::kScram+1);
    for (int id=People::kOfficer;id<=People::kScram;++id) {
        const auto& rig=people.rig(id);
        const auto& close=people.close()[id];
        CHECK(close.size()>rig.vertices.size());
        for (const auto* mesh:{&close,&rig.vertices}) {
            bool badge=false,valid=true;
            for (const auto& v:*mesh) {
                badge|=v.joints.x==anim::bone::Chest && v.color==police::kTrim;
                valid&=std::abs(glm::length(v.normal)-1.f)<.001f && glm::length(v.pos)<2.05f;
            }
            CHECK(badge);
            CHECK(valid);
        }
    }
}

TEST_CASE("police: patrol markings project onto body and doors and strobes stay above the roof") {
    using namespace police::livery;
    for (auto model:{gen::Model::Sedan,gen::Model::Van,gen::Model::CruiserBike}) {
        auto parts=gen::carParts(model,true);
        const auto count=parts.body.size();
        const auto doors=parts.doors[0].size();
        equip(parts,model);
        CHECK(parts.body.size()>count);
        if (!gen::isBike(model)) {
            CHECK(parts.doors[0].size()>doors);
            CHECK(parts.doors[1].size()>doors);
        }
        for (int i=0;i<2;++i) {
            const auto bar=flash(model,i);
            REQUIRE_FALSE(bar.empty());
            for (auto& v:bar) {
                CHECK(v.material==unsigned(Material::Lamp));
                CHECK(v.color==(i ? red : blue));
                CHECK(v.pos.y>barCentre(model).y-.06f);
            }
        }
    }
}

TEST_CASE("police: SCRAM lettering on the tactical van and close vest") {
    const auto van=police::livery::markings(true);
    std::vector<anim::SkinVertex> vest;
    police::equipment(vest,People::kScram-People::kOfficer,true);
    constexpr std::string_view word="SCRAM";
    for (int i=0;i<5;++i) for (int y=0;y<7;++y) for (int x=0;x<5;++x) {
        CAPTURE(i); CAPTURE(y); CAPTURE(x);
        const bool ink=(gen::lettering::glyph(word[i])[y] & (16u>>x))!=0;
        const int col=i*6+x-14,row=3-y;
        const float u=col*.041f,v=.91f+row*.034f;
        const auto painted=std::any_of(van.begin(),van.end(),[&](const auto& patch) {
            return patch.tint==police::livery::white && patch.x0<u && u<patch.x1 && patch.y0<v && v<patch.y1;
        });
        CHECK(painted==ink);
        bool stitched=false;
        for (std::size_t k=0;k+5<vest.size();k+=6) {
            const auto& a=vest[k];
            const auto& c=vest[k+2];
            if (a.pos.z!=.14f || a.normal.z!=1.f || a.joints.x!=anim::bone::Chest) continue;
            const float s=col*.008f,t=1.344f+row*.009f;
            stitched|=a.pos.x<s && s<c.pos.x && a.pos.y<t && t<c.pos.y;
        }
        CHECK(stitched==ink);
    }
}
