#include "anim/human.hpp"

#include <doctest.h>

#include <cmath>

namespace {

glm::vec3 at(const anim::Rig& rig, const anim::Pose& p, int b) {
    return glm::vec3(anim::globals(rig, p)[std::size_t(b)][3]);
}

anim::Pose sampled(const anim::Rig& rig, const char* clip, float t) {
    anim::Pose p = anim::restPose(rig);
    anim::sample(rig.clips[std::size_t(rig.clip(clip))], t, true, p);
    return p;
}

}              

TEST_CASE("human rig: proportions, bind pose and clips") {
    for (const anim::Build b : {anim::Build{anim::Sex::Male, 1.85f, 1.0f}, anim::Build{anim::Sex::Female, 1.65f, 0.9f}}) {
        const anim::Rig rig = anim::humanRig(b);
        CHECK(rig.nodes.size() == std::size_t(anim::bone::Count));
        CHECK(rig.joints.size() == rig.nodes.size());
        for (const char* name : {"Idle", "Walking", "Running", "Jump", "Aim", "Death"}) {
            CAPTURE(name);
            CHECK(rig.clip(name) >= 0);
        }
        CHECK(rig.node("Hand.R") == anim::bone::HandR);
        CHECK(rig.node("Shoulder.R") == anim::bone::ShoulderR);
        const anim::Pose rest = anim::restPose(rig);
        const auto j = anim::humanJoints(b);
        for (int i = 0; i < anim::bone::Count; ++i)
            CHECK(glm::length(at(rig, rest, i) - j[std::size_t(i)]) < 1e-5f);
        CHECK(j[anim::bone::HandR].x > 0.0f);                                
        CHECK(j[anim::bone::Head].y > 0.85f * b.height);
        CHECK(j[anim::bone::UpperLegL].y == doctest::Approx(0.5f * b.height));
    }
}

TEST_CASE("human clips: feet planted by IK, upright and calm while walking") {
    const anim::Build b{anim::Sex::Male, 1.8f, 1.0f};
    const anim::Rig rig = anim::humanRig(b);
    const anim::Clip& walk = rig.clips[std::size_t(rig.clip("Walking"))];
    const float ankle = anim::humanJoints(b)[anim::bone::FootL].y;
    float lo = 1e9f, hi = -1e9f, handLo = 1e9f, handHi = -1e9f, footLo = 1e9f, footHi = -1e9f;
    for (float t = 0.0f; t < walk.duration; t += walk.duration / 40.0f) {
        const anim::Pose p = sampled(rig, "Walking", t);
        const glm::vec3 head = at(rig, p, anim::bone::Head), hips = at(rig, p, anim::bone::Hips);
        lo = std::min(lo, hips.y), hi = std::max(hi, hips.y);
        CHECK(std::abs(head.z - hips.z) < 0.12f);            
        CHECK(std::abs(head.x) < 0.05f);
        const glm::vec3 hand = at(rig, p, anim::bone::HandR), foot = at(rig, p, anim::bone::FootL);
        handLo = std::min(handLo, hand.z), handHi = std::max(handHi, hand.z);
        footLo = std::min(footLo, foot.z), footHi = std::max(footHi, foot.z);
        CHECK(foot.y > ankle - 0.01f);                             
    }
    CHECK(hi - lo < 0.06f);                             
    CHECK(hi - lo > 0.005f);
    CHECK(handHi - handLo < 0.35f);                  
    CHECK(footHi - footLo > 0.6f);                       
                                                                           
    const anim::Pose p = sampled(rig, "Walking", 0.2f * walk.duration);
    CHECK(at(rig, p, anim::bone::FootL).y == doctest::Approx(ankle).epsilon(0.02));

                                                                         
    const anim::Pose run = sampled(rig, "Running", 0.1f);
    const glm::vec3 elbow = at(rig, run, anim::bone::LowerArmR), hand = at(rig, run, anim::bone::HandR);
    CHECK(elbow.y - hand.y < 0.2f);
    anim::Pose dead = anim::restPose(rig);
    anim::sample(rig.clips[std::size_t(rig.clip("Death"))], 5.0f, false, dead);
    for (int i = 0; i < anim::bone::Count; ++i) CHECK(at(rig, dead, i).y < 0.5f);
                                                                
    const anim::Pose aim = sampled(rig, "Aim", 0.3f);
    const glm::vec3 shoulder = at(rig, aim, anim::bone::UpperArmR), aimHand = at(rig, aim, anim::bone::HandR);
    CHECK(aimHand.z < shoulder.z - 0.45f);
    CHECK(std::abs(aimHand.y - shoulder.y) < 0.12f);
}

#include "anim/human_mesh.hpp"

TEST_CASE("human mesh: every look is a valid skinned body of its height, also up close") {
    int dresses = 0, beards = 0, flannels = 0;
    for (std::uint64_t seed = 0; seed < 40; ++seed)
    for (const int detail : {1, 3}) {
        if (detail > 1 && seed % 4) continue;                              
        const anim::Look look = anim::randomLook(seed, seed % 2 ? anim::Sex::Female : anim::Sex::Male);
        dresses += look.top == anim::Top::Dress;
        beards += look.beard;
        flannels += look.top == anim::Top::Flannel;
        const std::vector<anim::SkinVertex> v = anim::humanMesh(look, detail);
        CAPTURE(seed);
        CAPTURE(detail);
        REQUIRE(v.size() % 3 == 0);
        CHECK(v.size() / 3 > (detail > 1 ? 15000 : 2000));
        CHECK(v.size() / 3 < (detail > 1 ? 90000 : 9000));
        glm::vec3 lo(1e9f), hi(-1e9f);
        int skin = 0;
        for (const anim::SkinVertex& x : v) {
            lo = glm::min(lo, x.pos), hi = glm::max(hi, x.pos);
            CHECK(x.weights.x + x.weights.y + x.weights.z + x.weights.w == doctest::Approx(1.0f));
            for (int k = 0; k < 4; ++k) CHECK(int(x.joints[k]) < anim::bone::Count);
            CHECK(std::abs(glm::length(x.normal) - 1.0f) < 1e-3f);
            skin += x.material == Material::Skin;
        }
        CHECK(skin > 0);
        CHECK(lo.y == doctest::Approx(0.0f).epsilon(0.01));
        CHECK(hi.y > look.build.height - 0.03f);
        CHECK(hi.y < look.build.height + 0.07f);                         
        CHECK(hi.x - lo.x < 0.7f);                                          
        CHECK(hi.z - lo.z < 0.45f);
                                                     
        for (std::size_t i = 0; i < v.size(); i += 3) {
            const glm::vec3 n = glm::cross(v[i + 1].pos - v[i].pos, v[i + 2].pos - v[i].pos);
            CHECK(glm::dot(n, v[i].normal + v[i + 1].normal + v[i + 2].normal) >= 0.0f);
        }
    }
    CHECK(dresses > 0);
    CHECK(beards > 0);
    CHECK(flannels > 0);
}

#include "anim/skin_builder.hpp"

TEST_CASE("skin binds blend: joints merged, the four heaviest kept, weights summing to 1") {
    const anim::Bind a = anim::bind(1, 2, 0.25f), b = anim::bind(2, 3, 0.5f);
    const anim::Bind m = anim::mix(a, b, 0.5f);                                               
    float sum = 0.0f, w2 = 0.0f;
    for (int k = 0; k < 4; ++k) sum += m.weights[k], w2 += m.joints[k] == 2 ? m.weights[k] : 0.0f;
    CHECK(sum == doctest::Approx(1.0f));
    CHECK(w2 == doctest::Approx(0.375f));
    CHECK(anim::mix(a, b, 0.0f).weights[0] == doctest::Approx(0.75f));
}

#include "anim/animator.hpp"
#include "anim/human_mesh.hpp"

TEST_CASE("human talk: the jaw drops the chin and lower lip, gestures raise a forearm") {
    const anim::Look look = anim::randomLook(3, anim::Sex::Male);
    anim::Rig rig = anim::humanRig(look.build);
    rig.vertices = anim::humanMesh(look);
    int onJaw = 0;
    for (const anim::SkinVertex& v : rig.vertices)
        onJaw += v.joints[0] == anim::bone::Jaw || (v.joints[1] == anim::bone::Jaw && v.weights[1] > 0.0f);
    CHECK(onJaw > 20);
    const auto skinned = [&](const anim::Talk& t) {
        anim::Animator a(rig);
        a.setTalk(t);
        a.update({}, 0.1f);
        std::vector<glm::mat4> m;
        a.skin(0.0f, m);
        return m;
    };
    const std::vector<glm::mat4> shut = skinned({}), open = skinned({1.0f, 0.0f, 1.0f});
    const auto moved = [&](const anim::SkinVertex& v, const std::vector<glm::mat4>& m) {
        glm::vec4 p(0.0f);
        for (int k = 0; k < 4; ++k) p += v.weights[k] * (m[v.joints[k]] * glm::vec4(v.pos, 1.0f));
        return glm::vec3(p);
    };
    for (const anim::SkinVertex& v : rig.vertices) {
        if (v.joints[0] != anim::bone::Jaw || v.weights[0] < 0.99f) continue;                   
        CHECK(moved(v, open).y < moved(v, shut).y - 0.005f);
    }
    const glm::vec3 hand0(shut[anim::bone::HandR] * glm::vec4(anim::humanJoints(look.build)[anim::bone::HandR], 1.0f));
    const glm::vec3 hand1(open[anim::bone::HandR] * glm::vec4(anim::humanJoints(look.build)[anim::bone::HandR], 1.0f));
    CHECK(hand1.z < hand0.z - 0.15f);                 
    CHECK(hand1.y > hand0.y + 0.1f);
    const glm::vec3 handL(open[anim::bone::HandL] * glm::vec4(anim::humanJoints(look.build)[anim::bone::HandL], 1.0f));
    const glm::vec3 handL0(shut[anim::bone::HandL] * glm::vec4(anim::humanJoints(look.build)[anim::bone::HandL], 1.0f));
    CHECK(glm::length(handL - handL0) < 1e-4f);                        
}

namespace {

                                                                                   
float rayHit(const std::vector<anim::SkinVertex>& m, glm::vec3 o, glm::vec3 d, Material mat) {
    float best = 1.0f;
    for (std::size_t i = 0; i + 2 < m.size(); i += 3) {
        if (m[i].material != mat) continue;
        const glm::vec3 a = m[i].pos, e1 = m[i + 1].pos - a, e2 = m[i + 2].pos - a, p = glm::cross(d, e2);
        const float det = glm::dot(e1, p);
        if (std::abs(det) < 1e-14f) continue;
        const glm::vec3 tv = o - a, q = glm::cross(tv, e1);
        const float u = glm::dot(tv, p) / det, w = glm::dot(d, q) / det, t = glm::dot(e2, q) / det;
        if (u >= 0.0f && w >= 0.0f && u + w <= 1.0f && t > 0.0f) best = std::min(best, t);
    }
    return best;
}

}              

TEST_CASE("human face up close: both eyes stand out of the skin alike (the face sculpted on both halves)") {
    for (std::uint64_t seed : {1u, 2u}) {
        const anim::Look look = anim::randomLook(seed, seed % 2 ? anim::Sex::Female : anim::Sex::Male);
        for (int detail : {1,3}) {
            const auto m=anim::humanMesh(look,detail);
            const float scale=look.build.height/1.8f;
            float depth[2]{};
            for (int side=0;side<2;++side) {
                const float sign=side ? 1.f : -1.f;
                const float x=sign*scale*(look.build.sex==anim::Sex::Female ? .028f : .03f);
                const glm::vec3 origin{x,.935f*look.build.height+.008f*scale,-.25f};
                const glm::vec3 dir{0,0,1};
                const float iris=rayHit(m,origin,dir,Material::Glass);
                const float white=rayHit(m,origin,dir,Material::TrimPaint);
                depth[side]=rayHit(m,origin,dir,Material::Skin);
                CHECK(iris<white);
                CHECK(white<depth[side]);
                CHECK(depth[side]<.25f);

                for (float dx : {-.011f,.011f}) {
                    auto corner=origin+glm::vec3(dx*scale,0,0);
                    CHECK(rayHit(m,corner,dir,Material::TrimPaint)<rayHit(m,corner,dir,Material::Skin));
                }
            }
            CHECK(depth[0]==doctest::Approx(depth[1]).epsilon(.01));
        }
    }
}

TEST_CASE("weight transfer, wrist follow-through and idle glances keep a seamless loop") {
    const auto rig=anim::humanRig({anim::Sex::Male,1.8f,1.f});
    for (const char* name : {"Idle","Walking","Running"}) {
        const auto& clip=rig.clips[std::size_t(rig.clip(name))];
        auto first=sampled(rig,name,0);
        auto last=anim::restPose(rig);
        anim::sample(clip,clip.duration,false,last);
        float excursion=0;
        const int node=clip.name=="Idle" ? anim::bone::Head : anim::bone::HandR;
        for (int k=1;k<24;++k) {
            const auto pose=sampled(rig,name,clip.duration*k/24.f);
            excursion=std::max(excursion,glm::angle(pose[node].r*glm::inverse(first[node].r)));
        }
        CHECK(excursion>.10f);
        for (int j=0;j<anim::bone::Count;++j)
            CHECK(glm::distance(at(rig,first,j),at(rig,last,j))<.0001f);
    }
}

TEST_CASE("stance travels at the reference speed for different leg lengths") {
    for (const auto& build:{anim::Build{anim::Sex::Female,1.61f,.9f},anim::Build{anim::Sex::Male,1.91f,1.1f}}) {
        const auto rig=anim::humanRig(build);
        for (const char* name:{"Walking","Running"}) {
            const auto& clip=rig.clips[std::size_t(rig.clip(name))];
            const bool walk=clip.name=="Walking";
            const float start=.083f*clip.duration,end=(walk ? .367f : .226f)*clip.duration;
            const auto a=at(rig,sampled(rig,name,start),anim::bone::FootL);
            const auto b=at(rig,sampled(rig,name,end),anim::bone::FootL);
            CAPTURE(name);
            CHECK(std::abs((b.z-a.z)/(end-start)-(walk ? 1.6f : 4.5f))<.055f);
            CHECK(std::abs(b.x-a.x)<.004f);
            // The opposite arm leads the heel at initial contact.
            const auto strike=sampled(rig,name,0.f);
            CHECK(at(rig,strike,anim::bone::HandR).z<at(rig,strike,anim::bone::HandL).z-.12f);
        }
    }
}

TEST_CASE("close heads have a continuous nose, cheeks and a recessed orbital plane") {
    for (const auto sex:{anim::Sex::Female,anim::Sex::Male}) {
        auto look=anim::randomLook(32,sex);
        look.beard=false;
        look.hat=anim::Hat::None;
        const auto m=anim::humanMesh(look,3);
        const float h=look.build.height;
        const auto skin=[&](float x,float y) {
            return rayHit(m,{x*h/1.8f,.935f*h+y*h/1.8f,-.25f},{0,0,1},Material::Skin);
        };
        CHECK(skin(0,-.019f)<skin(.023f,-.019f)-.008f);
        for (float sign:{-1.f,1.f}) {
            CHECK(skin(sign*.031f,.008f)>skin(sign*.031f,-.012f)+.003f);
            CHECK(skin(sign*.031f,.008f)>skin(sign*.031f,.021f)+.002f);
        }
    }
}
