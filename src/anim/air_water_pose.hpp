#pragma once

#include "anim/poser.hpp"

#include <glm/gtc/matrix_transform.hpp>

namespace anim {

// Render origin at the waterline when swimming, otherwise at standing feet.
// Stroke, time remaining in the ejection tumble and canopy opening are 0..1.
struct AirWaterPose {
    bool swimming=false;
    float seconds=0, stroke=0, tumble=0, canopy=0, steer=0;
    float windPitch=0, flare=0, tuck=0, canopyDive=0;
};

// World axes relative to the render origin. Hands are the centres of the
// palms, not the wrist joints. Pair order is left, then right.
struct AirWaterAnchors {
    glm::vec3 hips{}, chest{}, head{};
    std::array<glm::vec3,2> hands{}, shoulders{};
};

namespace air_water {

using namespace bone;
using namespace posing;

// Wrist and elbow pole measured from a shoulder, mirrored on the left.
// Solve in the requested frame so body roll does not drag the recovering
// hand under water. The shoulder and elbow always keep their bind lengths.
struct Reach { glm::vec3 wrist, pole; };

inline void arm(Pose& p,int side,glm::quat frame,Reach reach,float scale,float twist,float flex) {
    const float sign=side ? 1.f : -1.f;
    const int arm=side ? UpperArmR : UpperArmL;
    reach.wrist.x*=sign;
    reach.pole.x*=sign;
    const auto upper=p[arm+1].t, lower=p[arm+2].t;
    const float a=glm::length(upper), b=glm::length(lower);
    const auto dir=glm::normalize(reach.wrist);
    const float d=std::clamp(glm::length(reach.wrist)*scale,std::abs(a-b)+.02f,.995f*(a+b));
    const auto projected=reach.pole-dir*glm::dot(reach.pole,dir);
    const auto pole=glm::normalize(glm::dot(projected,projected)>1e-8f
                                  ? projected : glm::cross(dir,std::abs(dir.z)<.9f ? kZ : kY));
    const float along=(a*a-b*b+d*d)/(2.f*d);
    const auto elbow=dir*along+pole*std::sqrt(std::max(0.f,a*a-along*along));
    const auto forearm=dir*d-elbow;
    const auto hinge=glm::normalize(glm::cross(elbow,forearm));
    const auto align=[&](glm::vec3 target,glm::vec3 rest) {
        const auto up=-glm::normalize(target);
        return glm::quat_cast(glm::mat3(hinge,up,glm::cross(hinge,up)))*glm::quat(glm::normalize(rest),-kY);
    };
    const auto humerus=align(elbow,upper);
    p[arm].r=glm::inverse(frame)*humerus;
    p[arm+1].r=glm::inverse(humerus)*align(forearm,lower);
    p[arm+2].r=euler(flex,sign*twist);
}

// Closed cubic path through extension, catch, pull, push, exit and high
// elbow recovery. The hand is in the water longer than it is in the air.
inline Reach crawl(float cycle) {
    constexpr std::array<Reach,8> keys={{
        {{ .02f,-.085f,-.585f},{1,.18f,.18f}},
        {{-.04f,-.295f,-.450f},{1,.22f,-.16f}},
        {{-.05f,-.515f,-.100f},{1,.25f,-.25f}},
        {{-.02f,-.380f, .340f},{1,.40f,-.15f}},
        {{ .04f,-.120f, .565f},{1,.70f,.02f}},
        {{ .18f, .090f, .370f},{.62f,1,.42f}},
        {{ .24f, .120f,-.020f},{.44f,1,.55f}},
        {{ .14f, .080f,-.410f},{.65f,.95f,.30f}}
    }};
    const float f=glm::fract(cycle)*8.f, t=glm::fract(f);
    const auto spline=[&](auto field) {
        const auto at=[&](int i) { return keys[(int(f)+i+8)%8].*field; };
        const auto a=at(-1), b=at(0), c=at(1), d=at(2);
        return b+.5f*t*((c-a)+t*((2.f*a-5.f*b+4.f*c-d)+t*(3.f*(b-c)+d-a)));
    };
    return {spline(&Reach::wrist),spline(&Reach::pole)};
}

inline float swim(Pose& p,const AirWaterPose& m,float scale) {
    const float cycle=m.seconds/1.24f, phase=cycle*2.f*kPi;
    const float pace=smooth(m.stroke), steer=std::clamp(m.steer,-1.f,1.f);
    const float lift=std::sin(phase), bob=std::sin(phase*2.f-.25f);
    const float breath=pace*smooth((-lift-.35f)/.65f);
    const float roll=-pace*lift;
    p[Hips].r=euler(glm::mix(-.23f,-1.30f,pace)+.035f*bob)*euler(0,.15f*roll);
    p[Spine].r=euler(.075f,.10f*roll,-.08f*steer);
    p[Chest].r=euler(.065f,.12f*roll);
    p[Neck].r=euler(.06f+.27f*pace,-.12f*roll+.28f*breath);
    p[Head].r=euler(.045f+.38f*pace+.08f*breath,-.22f*roll+.55f*breath-.17f*steer);
    const auto chest=p[Hips].r*p[Spine].r*p[Chest].r;
    for (int i=0;i<2;++i) {
        const float side=i ? 1.f : -1.f, a=phase+i*kPi;
        const float kick=std::sin(3.f*a);
        const int leg=i ? UpperLegR : UpperLegL, shoulder=i ? ShoulderR : ShoulderL;
        const float bend=glm::mix(1.36f+.22f*std::sin(a),.04f+.21f*kick,pace);
        p[leg].r=euler(bend,.1f*side*std::cos(a),side*glm::mix(.58f+.18f*std::cos(a),.065f,pace));
        p[leg+1].r=euler(-glm::mix(2.20f+.33f*std::sin(a-.9f),.24f+.18f*std::sin(3.f*a-.95f),pace));
        p[leg+2].r=euler(-.61f-.16f*pace,side*.1f);
        const auto pull=crawl(cycle+.5f*i);
        const auto scull=glm::vec3(.21f+.15f*std::sin(a),-.04f+.035f*bob,-.33f+.075f*std::cos(a));
        Reach reach{glm::mix(scull,pull.wrist,pace),glm::mix(glm::vec3(1,-.60f,.10f),pull.pole,pace)};
        reach.wrist.x+=.52f*pace*(1.f-pace);
        reach.pole.z+=1.3f*pace*(1.f-pace);
        p[shoulder].r=euler(0,side*.18f*std::cos(a)*pace,side*.10f*pace);
        arm(p,i,chest*p[shoulder].r,reach,scale,-.64f+.40f*std::sin(a),.07f-.12f*std::cos(a));
    }
    // Keep the mouth clear during a breath, with a higher chin while treading.
    return (glm::mix(.106f,.072f,pace)+.015f*bob+.032f*breath)*scale;
}

inline void fly(Pose& p,const AirWaterPose& m,float scale) {
    const float open=smooth(m.canopy), dive=1.f-open;
    const float eject=smooth(m.tumble)*dive, flail=4.f*eject*(1.f-eject);
    const float steer=std::clamp(m.steer,-1.f,1.f);
    const float t=m.seconds, sway=std::sin(2.4f*t), buffeting=std::sin(5.3f*t+.3f);
    // Rotate about the pelvis through a full turn instead of interpolating
    // equivalent endpoint quaternions, which would skip the ejection tumble.
    // Meet the oncoming air while the exit still has forward momentum.
    // Once gravity dominates, the pilot is belly down.
    const float divePitch=-1.62f-1.42f*m.tuck+.035f*buffeting+m.windPitch*(1.f-eject);
    const float hanging=.14f+.04f*sway-.44f*m.canopyDive;
    const float pitch=glm::mix(divePitch,hanging,open)+(2*kPi+1.69f)*eject;
    p[Hips].r=euler(pitch,.52f*flail,-.22f*steer+.61f*flail+.025f*sway);
    p[Spine].r=euler(.15f*dive-.25f*eject-.05f*open,.11f*steer);
    p[Chest].r=euler(.12f*dive-.19f*eject,-.07f*steer,.035f*buffeting);
    p[Neck].r=euler(.33f*dive-.48f*eject-.07f*open,-.15f*steer);
    p[Head].r=euler(.43f*dive-.56f*eject-.12f*open+.032f*sway,-.23f*steer);
    for (int i=0;i<2;++i) {
        const float side=i ? 1.f : -1.f, brake=std::max(m.flare,side*steer);
        const float ripple=std::sin(4.6f*t+3.3f*i);
        const int leg=i ? UpperLegR : UpperLegL, shoulder=i ? ShoulderR : ShoulderL;
        const float thigh=glm::mix(-.17f+.07f*ripple,.57f+.13f*side+.09f*sway,open);
        p[leg].r=euler(thigh+.22f*m.tuck+1.52f*eject+.47f*side*flail,side*.08f,
                       side*(glm::mix(.39f,.125f,open)-.27f*m.tuck-.24f*eject+.08f*steer*side));
        p[leg+1].r=euler(-.92f+.11f*ripple+.10f*side-.44f*eject+.10f*open+.68f*m.tuck);
        p[leg+2].r=euler(-.38f+.25f*open,side*.13f);
        // Spread, then reach up as the wing inflates. Steering draws one
        // toggle down towards the chest and leaves the other line taut.
        const glm::vec3 wide(.43f-.08f*brake,.31f+.03f*ripple,.085f+.06f*ripple);
        const auto spread=glm::mix(wide,glm::vec3(.11f,-.5f,.14f),m.tuck);
        const glm::vec3 grip(.15f,.355f-.29f*brake,-.27f-.08f*brake);
        Reach reach{glm::mix(spread,grip,open),{1,-.52f,.06f}};
        reach.wrist=glm::mix(reach.wrist,glm::vec3(.08f,.055f,-.39f),eject);
        reach.wrist.y+=flail*side*.20f;
        p[shoulder].r=euler(0,.09f*side*open,side*(.10f+.13f*open));
        arm(p,i,p[shoulder].r,reach,scale,-.18f-.36f*open,.06f+.26f*open);
    }
}

}

inline AirWaterAnchors airWaterSkin(const Rig& rig,const AirWaterPose& motion,float yaw,
                                    std::vector<glm::mat4>& joints) {
    using namespace bone;
    auto pose=restPose(rig);
    const float scale=pose[Hips].t.y/.936f;
    float waterline=0.f;
    if (motion.swimming) waterline=air_water::swim(pose,motion,scale);
    else air_water::fly(pose,motion,scale);
    const auto g=globals(rig,pose);
    auto model=glm::rotate(glm::mat4(1),-yaw,posing::kY);
    if (motion.swimming) model[3].y=waterline-g[Head][3].y;
    skinMatrices(rig,g,model,joints);
    joints.push_back(glm::mat4(0));
    const auto at=[&](int i,float down=0.f) {
        return glm::vec3(model*g[std::size_t(i)]*glm::vec4(0,-down*scale,0,1));
    };
    return {at(Hips),at(Chest),at(Head),{at(HandL,.082f),at(HandR,.082f)},
            {at(UpperArmL),at(UpperArmR)}};
}

}
