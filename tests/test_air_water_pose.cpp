#include "anim/air_water_pose.hpp"
#include "anim/human_mesh.hpp"

#include <doctest.h>

#include <cmath>
#include <utility>

namespace {

using namespace anim;
using namespace anim::bone;

const Rig& pilot() {
    static const Rig rig=humanRig({Sex::Male,1.82f,1.f});
    return rig;
}

struct Frame {
    std::vector<glm::mat4> joints;
    AirWaterAnchors anchors;
    explicit Frame(const AirWaterPose& m,float yaw=0.f)
        : anchors(airWaterSkin(pilot(),m,yaw,joints)) {}
    glm::vec3 at(int i) const {
        return glm::vec3((joints[i]*glm::inverse(pilot().joints[i].inverseBind))[3]);
    }
};

TEST_CASE("swimming: scull, breathe, pull under water and recover with elbow high") {
    const Frame tread({.swimming=true});
    CHECK(tread.anchors.hips.y<-.50f);
    CHECK(std::abs(tread.anchors.head.z)<.2f);
    CHECK(tread.at(LowerLegL).z<tread.at(FootL).z);
    const Frame glide({.swimming=true,.stroke=1});
    CHECK(glide.anchors.hips.y>-.3f);
    CHECK(glide.anchors.hands[0].z<glide.anchors.head.z-.4f);
    CHECK(glide.anchors.hands[1].z>glide.anchors.hips.z);
    const Frame pull({.swimming=true,.seconds=.31f,.stroke=1});
    CHECK(pull.anchors.hands[0].y<-.4f);
    CHECK(pull.anchors.hands[1].y>.05f);
    CHECK(pull.at(LowerArmR).y>pull.anchors.hands[1].y+.08f);
    const Frame recover({.swimming=true,.seconds=.93f,.stroke=1});
    CHECK(recover.anchors.hands[1].y<-.4f);
    CHECK(recover.anchors.hands[0].y>.05f);
    CHECK(recover.at(LowerArmL).y>recover.anchors.hands[0].y+.08f);
    CHECK(recover.anchors.head.y>pull.anchors.head.y);
    const Frame end({.swimming=true,.seconds=1.24f,.stroke=1});
    for (int i=0;i<Count;++i) CHECK(glm::distance(glide.at(i),end.at(i))<.0001f);
}

TEST_CASE("swimming: treading and kicking clear the 1.30 metre shallows in boots") {
    Look look;
    look.build.height=1.82f;
    look.shoes=Shoes::Boots;
    const auto mesh=humanMesh(look,1);
    for (float pace:{0.f,.3f,.6f,1.f}) {
        CAPTURE(pace);
        float depth=0.f;
        for (int i=0;i<24;++i) {
            const Frame f({.swimming=true,.seconds=1.24f*i/24,.stroke=pace});
            for (const auto& v:mesh) if (v.pos.y<.24f) {
                float y=0.f;
                for (int j=0;j<4;++j)
                    y+=v.weights[j]*(f.joints[v.joints[j]]*glm::vec4(v.pos,1.f)).y;
                depth=std::max(depth,-y);
            }
        }
        CHECK(depth>.5f);
        CHECK(depth<1.30f);
    }
}

TEST_CASE("airborne: ejection rolls over the hips, levels belly down and cuts back to freefall") {
    const Frame seated({.tumble=1.f}), flip({.tumble=.5f}), dive({});
    CHECK(seated.at(LowerLegL).z<-.3f);
    CHECK(seated.anchors.head.y>seated.anchors.hips.y+.55f);
    CHECK(flip.anchors.head.y<flip.anchors.hips.y-.3f);
    CHECK(flip.at(FootL).y>flip.anchors.hips.y);
    CHECK(dive.anchors.head.z<-.55f);
    CHECK(dive.anchors.hands[0].x<-.55f);
    CHECK(dive.anchors.hands[1].x>.55f);
    CHECK(dive.at(FootR).z>.4f);
    CHECK(dive.at(FootR).y>dive.anchors.hips.y+.22f);
    CHECK((dive.joints[Chest]*glm::vec4(0,0,-1,0)).y<-.92f);
    const Frame wind({.windPitch=1.42f});
    CHECK(wind.anchors.head.y>wind.anchors.hips.y+.5f);
    const Frame turned({},anim::posing::kPi*.5f);
    CHECK(turned.anchors.head.x>.55f);
    CHECK(std::abs(turned.anchors.head.z)<.02f);
    Frame last({.canopy=1.f});
    for (int i=1;i<=17;++i) {
        const float u=float(i)/17.f;
        Frame current({.seconds=.28f*u,.canopy=1.f-u});
        CHECK(glm::distance(last.anchors.head,current.anchors.head)<.14f);
        CHECK(glm::distance(last.anchors.hands[0],current.anchors.hands[0])<.24f);
        last=std::move(current);
    }
    CHECK(last.anchors.head.z<-.55f);
}

TEST_CASE("airborne: both toggles follow the palms through turns") {
    for (float yaw:{0.f,1.f,-2.f}) {
        const Frame neutral({.canopy=1.f},yaw);
        const auto& a=neutral.anchors;
        const Frame flare({.canopy=1.f,.flare=1.f},yaw);
        for (int side:{0,1}) {
            CHECK(a.hands[side].y>1.85f);
            CHECK(flare.anchors.hands[side].y<a.hands[side].y-.22f);
            CHECK(glm::distance(a.shoulders[side],neutral.at(side ? UpperArmR : UpperArmL))<.0001f);
            const int hand=side ? HandR : HandL;
            const auto offset=a.hands[side]-neutral.at(hand);
            CHECK(glm::length(offset)==doctest::Approx(.083f).epsilon(.01f));
            CHECK(glm::dot(offset,glm::vec3(neutral.joints[hand][1]))<-.08f);
            const Frame brake({.canopy=1.f,.steer=side ? 1.f : -1.f},yaw);
            CHECK(brake.anchors.hands[side].y<a.hands[side].y-.22f);
            CHECK(brake.anchors.hands[1-side].y>brake.anchors.hands[side].y+.27f);
        }
    }
}

TEST_CASE("air and water poses: full cycles keep the limbs connected across builds") {
    for (Build build: {Build{Sex::Male,1.82f,1.f},Build{Sex::Female,1.57f,.9f}}) {
        const auto rig=humanRig(build);
        for (int mode=0;mode<5;++mode) {
            CAPTURE(mode);
            AirWaterAnchors last;
            std::vector<glm::mat4> joints;
            for (int i=0;i<=120;++i) {
                CAPTURE(i);
                const float f=i/120.f;
                const AirWaterPose pose{mode<3,1.24f*f,mode*.5f,mode==3 ? 1.f-f : 0.f,
                                        mode==4 ? f : 0.f,2.f*f-1.f};
                const auto a=airWaterSkin(rig,pose,.27f,joints);
                REQUIRE(joints.size()==rig.joints.size()+1);
                CHECK(joints.back()==glm::mat4(0));
                if (pose.swimming) {
                    CHECK(a.head.y>.03f);
                    CHECK(a.head.y<.14f);
                }
                for (int hand:{HandL,HandR}) {
                    const auto point=[&](int j) {
                        return glm::vec3((joints[j]*glm::inverse(rig.joints[j].inverseBind))[3]);
                    };
                    const int side=hand==HandR;
                    CHECK(glm::distance(point(hand-1),a.shoulders[side])==
                          doctest::Approx(glm::length(rig.nodes[hand-1].rest.t)).epsilon(.0001f));
                    CHECK(glm::distance(point(hand),point(hand-1))==
                          doctest::Approx(glm::length(rig.nodes[hand].rest.t)).epsilon(.0001f));
                    if (i) CHECK(glm::distance(a.hands[side],last.hands[side])<.18f);
                }
                last=a;
            }
        }
    }
}

}
