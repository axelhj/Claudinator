                                                                                             
                                                                                           
                                                                                         
#include "anim/human.hpp"
#include "anim/poser.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

namespace anim {

namespace {

using namespace posing;

struct Gait {
    float duration;                                
    float stance;                                               
    float front, back;                                                                          
    float lift;                             
    float toeOff;                                                 
    float reach;                                                                      
    float sink;                                                       
    float lean, twist, pelvisYaw, sway;
    float armSwing, armOut, elbow, elbowSwing;
};

// Stance travel divided by contact time matches the animator's reference
// speeds of 1.6 and 4.5 m/s. Scale the period with leg length below.
constexpr Gait kWalk{.90f,.55556f,.362f,.438f,.062f,.55f,.999f,.039f,.038f,.064f,.078f,.021f,
                     .181f,.124f,.263f,.135f};
constexpr Gait kRun{.65f,.32f,.326f,.61f,.254f,.85f,.974f,.041f,.154f,.115f,.102f,.011f,
                    .525f,.164f,1.235f,.285f};

Clip gaitClip(const Rig& rig, const Build& b, const Gait& g, const char* name) {
    constexpr int kKeys = 48;
    const bool running=g.stance<.5f;
    const float heel=running ? .095f : .226f;
    Poser probe(rig, b);
    const float s = probe.scale(), ankleY = probe.joint(bone::FootL).y, ball = 0.13f * s;
    struct Foot {
        float fwd, y, pitch;
        bool down;
    };
    const auto foot = [&](float phase) {
        Foot f{};
        if (phase < g.stance) {
            const float u = phase / g.stance;
            f.fwd = (g.front - (g.front + g.back) * u) * s;
            f.pitch = heel*(1.f-smooth(u/.18f))-g.toeOff*smooth((u-.56f)/.44f);
            f.down = true;
        } else {
            const float u = (phase - g.stance) / (1.0f - g.stance);
            // The heel folds up first. Let the foot reach slightly ahead
            // and sweep back as it lands instead of stopping at contact.
            const float lead=(running ? .76f : .48f)*u*u*(1.f-u)*(2.f*u-1.f);
            f.fwd=(-g.back+(g.front+g.back)*(smooth(u)+lead))*s;
            f.pitch=glm::mix(-g.toeOff,heel,smooth((u-.085f)/.74f));
            f.down = false;
        }
        const float u=glm::clamp((phase-g.stance)/(1.f-g.stance),0.f,1.f);
        const float lift=std::sin(kPi*u)*(1.f+(running ? .61f : .24f)*(1.f-2.f*u));
        f.y=ankleY+ball*std::sin(std::max(-f.pitch,0.f))+.063f*s*std::max(f.pitch,0.f)+g.lift*s*lift;
        return f;
    };
                                                                               
    std::vector<float> hipY(kKeys);
    const float rest = probe.joint(bone::Hips).y, above = probe.hipAboveJoint();
    for (int k = 0; k < kKeys; ++k) {
        const float phase = float(k) / kKeys;
        float y = rest - g.sink * s * 0.5f;                            
        for (int side = 0; side < 2; ++side) {
            const Foot f = foot(std::fmod(phase + 0.5f * float(side), 1.0f));
            if (!f.down) continue;
            const float l = g.reach * probe.legLength();
            y = std::min(y, f.y + std::sqrt(std::max(l * l - f.fwd * f.fwd, 0.01f)) + above);
        }
        // Absorb load as the planted knee bends, then rise through push-off.
        const float compression=.5f+.5f*std::cos(4.f*kPi*(phase-(running ? .115f : .045f)));
        hipY[k]=std::min(y,rest-s*(g.sink+compression*(running ? .053f : .013f)));
    }
    for (int pass = 0; pass < 3; ++pass) {
        const std::vector<float> h = hipY;
        for (int k = 0; k < kKeys; ++k)
            hipY[std::size_t(k)] = 0.25f * h[std::size_t((k + kKeys - 1) % kKeys)] + 0.5f * h[std::size_t(k)] +
                                   0.25f * h[std::size_t((k + 1) % kKeys)];
    }
    std::vector<float> times;
    std::vector<Pose> poses;
    for (int k = 0; k <= kKeys; ++k) {
        const float phase = float(k % kKeys) / kKeys, c = std::cos(2.0f * kPi * phase);
        Poser p(rig, b);
        const float a=2.f*kPi*phase, load=std::sin(a-.15f);
        const float roll=(running ? -.031f : -.053f)*load, beat=std::sin(2*a-.52f);
        const float follow=std::sin(a-.44f);
        p.hips({-g.sway*s*load,hipY[std::size_t(k%kKeys)]-rest,0.f},
               euler(-.4f*g.lean,-g.pelvisYaw*c,roll));
        p.torso(g.lean+.011f*beat,g.twist*std::cos(a-.29f)+g.pelvisYaw*c,.009f*beat);
        p.pose[bone::Spine].r*=euler(0,0,-.8f*roll);
        p.pose[bone::Chest].r*=euler(0,0,-.65f*roll);
        p.pose[bone::Neck].r*=euler(0,0,.45f*roll);
        p.pose[bone::Head].r*=euler(.009f*std::sin(2*a-.96f),.018f*follow,.009f*load);
        for (int side=0;side<2;++side) {
            const Foot f=foot(std::fmod(phase+.5f*float(side),1.f));
            const glm::vec3 ankle=p.joint(side==0 ? bone::FootL : bone::FootR);
            p.leg(side,{ankle.x*(running ? .69f : .81f),f.y,ankle.z-f.fwd},f.pitch);

            const float sign=side==0 ? -1.f : 1.f;
            const float swing=sign*std::cos(a-.17f), trail=sign*follow;
            const float elbow=g.elbow+g.elbowSwing*(.16f+.64f*swing+.48f*trail);
            p.arm(side,g.armSwing*swing-(running ? .085f : .118f),
                  g.armOut+.023f*trail,elbow,-.057f+.028f*swing+.013f*beat);
            const int arm=side==0 ? bone::UpperArmL : bone::UpperArmR;
            // Shoulder leads the elbow. The forearm swings in toward
            // the midline as the hand comes forward.
            p.pose[arm].r*=euler(0,sign*(running ? .245f : .132f)*(.66f+.34f*swing),0);
            const int hand=side==0 ? bone::HandL : bone::HandR;
            p.pose[hand].r*=euler(.12f*trail,sign*.08f*swing,-.07f*sign*trail);
        }
        times.push_back(g.duration*s*float(k)/kKeys);
        poses.push_back(p.pose);
    }
    return makeClip(name, times, poses);
}

Clip idleClip(const Rig& rig, const Build& b) {
    constexpr int kKeys=64;
    constexpr float kDuration=10.f;
    std::vector<float> times;
    std::vector<Pose> poses;
    for (int k=0;k<=kKeys;++k) {
        const float a=2.f*kPi*float(k%kKeys)/kKeys;
        const float weight=std::tanh(1.7f*std::sin(a)), breath=std::sin(3*a+.26f*std::sin(a));
        const float glance=.19f*std::pow(std::max(0.f,std::sin(a-.6f)),6.f)
                           -.125f*std::pow(std::max(0.f,-std::sin(a+.23f)),8.f);
        Poser p(rig,b);
        p.hips(glm::vec3(.034f*weight,-.017f+.0035f*breath,.005f*std::sin(2*a))*p.scale(),
               euler(0,.045f*weight,.033f*weight));
        p.torso(.026f-.022f*breath,-.078f*weight,.022f*std::sin(2*a));
        p.pose[bone::Spine].r*=euler(0,0,-.055f*weight);
        p.pose[bone::Head].r*=euler(-.035f*std::sin(a),glance,.02f*weight);
        p.feet();
        for (int side=0;side<2;++side) {
            const float bias=(side ? 1.f : -1.f)*weight;
            p.arm(side,-.068f+.044f*bias+.017f*breath,.122f-.017f*bias,
                  .24f+.069f*bias-.033f*breath,-.066f+.024f*breath-.028f*bias);
        }
        times.push_back(kDuration*float(k)/kKeys);
        poses.push_back(p.pose);
    }
    return makeClip("Idle", times, poses);
}

                                                                                        
struct LegAt {
    float fwd = 0.0f, lift = 0.0f, toes = 0.0f;
};

                                                                                               
                                                                
Pose lungePose(const Rig& rig, const Build& b, float down, float lean, LegAt front, LegAt rear,
               float armFront, float armBack, float elbow) {
    Poser p(rig, b);
    const float s = p.scale();
    p.hips({0.0f, -down * s, 0.0f}, euler(-lean));
    p.torso(0.5f * lean, 0.0f);
    for (int side = 0; side < 2; ++side) {
        const LegAt l = side == 0 ? front : rear;
        const glm::vec3 a = p.joint(side == 0 ? bone::FootL : bone::FootR);
        p.leg(side, {a.x, a.y + l.lift * s, a.z - l.fwd * s}, l.toes);
        p.arm(side, side == 1 ? armFront : armBack, 0.12f, elbow);
    }
    return p.pose;
}

                                                                                              
                                                                                            
                                                                                                
                  
Clip leapClip(const Rig& rig, const Build& b) {
    return makeClip("Leap", {0.0f, 0.5f, 1.0f},
                    {lungePose(rig, b, 0.0f, 0.18f, {0.22f, 0.28f, -0.1f}, {-0.38f, 0.04f, -0.6f}, 0.7f, -0.6f, 0.4f),
                     lungePose(rig, b, 0.0f, 0.12f, {0.42f, 0.38f, 0.0f}, {-0.46f, 0.42f, -0.4f}, 0.9f, -0.8f, 0.5f),
                     lungePose(rig, b, 0.0f, 0.06f, {0.38f, 0.06f, 0.25f}, {-0.3f, 0.26f, -0.3f}, 0.4f, -0.4f, 0.35f)});
}

                                                                                           
                                                    
Clip jumpClip(const Rig& rig, const Build& b) {
    const auto stand = [&] { return lungePose(rig, b, 0.01f, 0.0f, {}, {}, 0.03f, 0.03f, 0.12f); };
    return makeClip("Jump", {0.0f, 0.15f, 0.3f, 0.5f, 0.6f, 0.71f},
                    {stand(),
                                                                                     
                     lungePose(rig, b, 0.18f, 0.3f, {0.05f, 0.0f, 0.0f}, {-0.15f, 0.0f, -0.3f}, -0.4f, -0.5f, 0.3f),
                     lungePose(rig, b, 0.0f, 0.18f, {0.22f, 0.28f, -0.1f}, {-0.38f, 0.04f, -0.6f}, 0.7f, -0.6f, 0.4f),
                     lungePose(rig, b, 0.0f, 0.06f, {0.38f, 0.06f, 0.25f}, {-0.3f, 0.26f, -0.3f}, 0.4f, -0.4f, 0.35f),
                                                                                 
                     lungePose(rig, b, 0.16f, 0.22f, {0.3f, 0.0f, 0.0f}, {-0.2f, 0.12f, -0.4f}, 0.3f, -0.2f, 0.3f),
                     stand()});
}

                                                                                  
Clip aimClip(const Rig& rig, const Build& b) {
    Poser p(rig, b);
    p.arm(1, 1.52f, -0.06f, 0.03f, 0.05f);
    p.rot(bone::HandR, euler(0.0f));
    return makeClip("Aim", {0.0f, 1.0f}, {p.pose, p.pose});
}

                                                                              
Clip deathClip(const Rig& rig, const Build& b) {
    std::vector<Pose> poses{standing(rig, b)};
    {
        Poser p(rig, b);
        const float s = p.scale();
        p.hips({0.0f, -0.28f * s, 0.06f * s}, euler(0.2f));
        p.torso(-0.1f, 0.0f, 0.2f);
        p.feet(0.04f);
        p.arm(0, 0.4f, 0.5f, 0.4f);
        p.arm(1, 0.3f, 0.6f, 0.3f);
        poses.push_back(p.pose);
    }
    {
        Poser p(rig, b);
        const float s = p.scale(), rest = p.joint(bone::Hips).y;
        p.hips({0.0f, 0.17f * s - rest, 0.22f * s}, euler(0.6f));
        p.torso(0.1f, 0.0f);
        for (int side = 0; side < 2; ++side) {
            const glm::vec3 a = p.joint(side == 0 ? bone::FootL : bone::FootR);
            p.leg(side, {a.x * 1.4f, a.y, a.z - 0.35f * s}, 0.2f);
        }
        p.arm(0, -0.4f, 0.6f, 0.3f);
        p.arm(1, -0.5f, 0.5f, 0.3f);
        poses.push_back(p.pose);
    }
    {
        Poser p(rig, b);
        const float s = p.scale(), rest = p.joint(bone::Hips).y;
        p.hips({0.0f, 0.11f * s - rest, 0.45f * s}, euler(1.52f));
        p.torso(-0.05f, 0.0f, 0.15f);
        p.rot(bone::UpperLegL, euler(0.05f, 0.0f, -0.08f));
        p.rot(bone::UpperLegR, euler(0.02f, 0.0f, 0.1f));
        p.rot(bone::LowerLegL, euler(-0.1f));
        p.rot(bone::LowerLegR, euler(-0.05f));
        p.rot(bone::FootL, euler(-0.9f));
        p.rot(bone::FootR, euler(-1.0f));
        p.arm(0, 0.1f, 0.9f, 0.3f);
        p.arm(1, 0.2f, 0.7f, 0.4f);
        poses.push_back(p.pose);
    }
    return makeClip("Death", {0.0f, 0.35f, 0.7f, 1.2f}, poses);
}

                                                                                           
Clip getUpFrontClip(const Rig& rig, const Build& b) {
    std::vector<Pose> poses;
    const auto key = [&](float hipY, float hipZ, float pitch, float thighL, float shinL, float thighR, float shinR,
                         float arms, float elbow) {
        Poser p(rig, b);
        const float s = p.scale(), rest = p.joint(bone::Hips).y;
        p.hips({0.0f, hipY * s - rest, hipZ * s}, euler(-pitch));
        p.torso(0.0f, 0.0f, std::min(pitch, 1.0f) * 0.6f);
        p.rot(bone::UpperLegL, euler(thighL));
        p.rot(bone::LowerLegL, euler(shinL));
        p.rot(bone::UpperLegR, euler(thighR));
        p.rot(bone::LowerLegR, euler(shinR));
        p.rot(bone::FootL, euler(-0.6f));
        p.rot(bone::FootR, euler(-0.6f));
        p.arm(0, arms, 0.25f, elbow);
        p.arm(1, arms, 0.25f, elbow);
        poses.push_back(p.pose);
    };
    key(0.12f, -0.45f, 1.52f, 0.0f, -0.1f, 0.0f, -0.1f, 0.4f, 1.6f);                                       
    key(0.3f, -0.3f, 1.25f, 0.2f, -0.3f, 0.2f, -0.3f, 1.25f, 0.1f);                      
    key(0.47f, -0.05f, 0.35f, 0.35f, -1.6f, 0.35f, -1.6f, 0.6f, 0.3f);                      
    key(0.5f, 0.0f, 0.25f, 1.6f, -1.5f, 0.25f, -1.55f, 0.4f, 0.4f);                           
    poses.push_back(standing(rig, b));                                             
    return makeClip("GetUpFront", {0.0f, 0.5f, 1.0f, 1.4f, 1.9f}, poses);
}

}              

void addHumanClips(Rig& rig, const Build& b) {
    rig.clips.push_back(idleClip(rig, b));
    rig.clips.push_back(gaitClip(rig, b, kWalk, "Walking"));
    rig.clips.push_back(gaitClip(rig, b, kRun, "Running"));
    rig.clips.push_back(jumpClip(rig, b));
    rig.clips.push_back(leapClip(rig, b));
    rig.clips.push_back(aimClip(rig, b));
    rig.clips.push_back(deathClip(rig, b));
    rig.clips.push_back(getUpFrontClip(rig, b));
    addSeatedClips(rig, b);
}

}                   
