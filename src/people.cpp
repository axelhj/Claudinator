#include "people.hpp"
#include "police/uniform.hpp"

#include "anim/field_kit.hpp"
#include "gen/motorcycle.hpp"
#include "missions/mission.hpp"
#include "rng.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace {

anim::Look playerLook() {                                      
    anim::Look l = anim::randomLook(rng::hash(7, 0x9A7E), anim::Sex::Male);
    l.build = {anim::Sex::Male, 1.82f, 1.0f};
    l.skin = {0.66f, 0.42f, 0.3f};
    l.hair = anim::Hair::Short, l.hairColor = {0.04f, 0.025f, 0.015f}, l.hat = anim::Hat::None, l.beard = false;
    l.top = anim::Top::Flannel, l.topColor = {0.4f, 0.03f, 0.03f};
    l.bottom = anim::Bottom::Jeans, l.bottomColor = {0.045f, 0.07f, 0.15f};
    l.shoes = anim::Shoes::Boots, l.shoeColor = {0.12f, 0.06f, 0.03f};
    return l;
}

void helmet(std::vector<anim::SkinVertex>& mesh,const anim::Look& look,int id) {
    constexpr glm::vec3 colours[]={{.81f,.82f,.75f},{.044f,.054f,.075f},{.65f,.067f,.028f},{.083f,.147f,.205f}};
    const float h=look.build.height;
    const auto head=glm::vec3(0,.935f*h,-.005f);
    std::vector<Vertex> shell;
    gen::bike::fullFace(shell,{}, {Material::TrimPaint,colours[id%4]}, {Material::TrimPaint,{.054f,.09f,.12f}});
    const glm::vec3 size(-1,1,-1);
    for (const auto& v:shell) {
        anim::SkinVertex vertex;
        vertex.pos=head+v.pos*size*(h/1.82f);
        vertex.normal=v.normal*size;
        vertex.color=v.color;
        vertex.material=Material(v.material);
        vertex.joints.x=anim::bone::Head;
        mesh.push_back(vertex);
    }
}

}

People::People(std::uint64_t seed) {
    looks_.push_back(playerLook());
    for (int i = 1; i < kVariants; ++i)
        looks_.push_back(anim::randomLook(rng::hash(seed, 0x9E091E, i), i % 2 ? anim::Sex::Female : anim::Sex::Male));
    for (int s = 0; s < kGivers; ++s) {                                                          
        anim::Look l = anim::randomLook(rng::hash(seed, 0x61BE5, s), s % 2 ? anim::Sex::Female : anim::Sex::Male);
        l.build.girth = 1.18f;
        l.top = anim::Top::Blazer, l.topColor = missions::seriesColour(missions::Series(s)) * 0.8f;
        l.accent = {0.92f, 0.92f, 0.9f};
        l.bottom = anim::Bottom::Chinos, l.bottomColor = {0.06f, 0.06f, 0.07f};
        l.shoes = anim::Shoes::Smart, l.shoeColor = {0.04f, 0.03f, 0.03f};
        l.hat = anim::Hat::None;
        looks_.push_back(l);
    }
    for (const anim::Look& l : looks_) {
        anim::Rig rig = anim::humanRig(l.build);
        rig.vertices = anim::humanMesh(l);
        rigs_.push_back(std::move(rig));
        close_.push_back(anim::humanMesh(l, kCloseDetail));
    }
    for (int i = 0; i < military::kit::kLooks; ++i) {
        const auto& look = looks_.emplace_back(military::kit::uniform(seed, i));
        auto& rig = rigs_.emplace_back(anim::humanRig(look.build));
        rig.vertices = military::kit::dressed(look, i, false);
        close_.push_back(military::kit::dressed(look, i, true));
    }
    auto pilot=military::kit::uniform(seed,3);
    pilot.build=looks_[0].build;
    pilot.skin=looks_[0].skin;
    pilot.topColor={.105f,.147f,.091f};
    pilot.bottomColor=pilot.topColor*.88f;
    looks_.push_back(pilot);
    for (auto color:{glm::vec3(.047f,.066f,.084f),glm::vec3(.205f,.09f,.048f)}) {
        auto look=looks_[0];
        look.top=anim::Top::TrackJacket;
        look.topColor=color;
        look.accent={.86f,.77f,.58f};
        looks_.push_back(look);
    }
    for (int i=0;i<kRiders;++i) {
        auto look=looks_[i+1];
        look.hat=anim::Hat::None;
        look.hair=anim::Hair::Bald;
        look.beard=false;
        if (look.top==anim::Top::Dress) look.top=anim::Top::Tee;
        if (look.bottom==anim::Bottom::Skirt) look.bottom=anim::Bottom::Jeans;
        looks_.push_back(look);
    }
    for (int i=0;i<4;++i) looks_.push_back(police::uniform(seed,i));
    for (int i=kPilot;i<int(looks_.size());++i) {
        const auto& look=looks_[i];
        auto& rig=rigs_.emplace_back(anim::humanRig(look.build));
        const auto make=[&](bool detail) {
            if (i==kPilot) return military::kit::dressed(look,3,detail);
            auto mesh=anim::humanMesh(look,detail ? kCloseDetail : 1);
            if (i>=kOfficer) {
                police::equipment(mesh,i-kOfficer,detail);
                if (i==kMotorOfficer) helmet(mesh,look,0);
            } else if (i>=kRiding) helmet(mesh,look,i-kRiding);
            return mesh;
        };
        rig.vertices=make(false);
        close_.push_back(make(true));
    }
}

void lineup(const People& people, glm::dvec3 centre, float yaw, float time, std::vector<int>& variants,
            std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints, bool playerOnly) {
    const glm::dvec3 right(std::cos(yaw), 0.0, std::sin(yaw)), ahead(std::sin(yaw), 0.0, -std::cos(yaw));
    const glm::mat4 turn = playerOnly ? glm::mat4(1.0f) : glm::rotate(glm::mat4(1.0f), -yaw - 3.14159265f, glm::vec3(0, 1, 0));                
    std::vector<glm::mat4> skin;
    for (int v = 0; v < (playerOnly ? 1 : People::kVariants); ++v) {
        const anim::Rig& rig = people.rig(v);
        anim::Pose pose = anim::restPose(rig);
        const int clip = rig.clip(v % 2 ? "Walking" : "Idle");
        anim::sample(rig.clips[std::size_t(clip)], time + 0.37f * float(v), true, pose);
        anim::skinMatrices(rig, anim::globals(rig, pose), turn, skin);
        skin.push_back(glm::mat4(0.0f));            
        joints.insert(joints.end(), skin.begin(), skin.end());
        constexpr int kRow = People::kVariants / 2;                                     
        feet.push_back(playerOnly ? centre : centre + right * (0.8 * (double(v % kRow) - 0.5 * (kRow - 1)) + 0.4 * (v / kRow)) +
                       ahead * (3.0 * (v / kRow)));
        variants.push_back(v);
    }
}
