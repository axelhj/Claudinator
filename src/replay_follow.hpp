#pragma once

#include "replay_camera.hpp"

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace replay {

enum class Mode { Walk, Swim, Bike, Car, Boat, Train, Fall, Canopy, Helicopter, Plane };
inline bool aircraft(Mode m) { return m==Mode::Helicopter || m==Mode::Plane; }

inline const char* label(Mode m) {
    switch (m) {
    case Mode::Walk:return "ON FOOT";
    case Mode::Swim:return "SWIM";
    case Mode::Bike:return "MOTORCYCLE";
    case Mode::Car:return "DRIVE";
    case Mode::Boat:return "BOAT";
    case Mode::Train:return "TRAIN";
    case Mode::Fall:return "FREEFALL";
    case Mode::Canopy:return "PARACHUTE";
    case Mode::Helicopter:return "HELICOPTER";
    case Mode::Plane:return "FLIGHT";
    }
    return "";
}

struct Subject {
    glm::dvec3 at{};
    glm::vec3 forward{0,0,-1};
    Mode mode=Mode::Walk;
    double size=1.; // Vehicle length or aircraft span in metres.
    bool inside=false;

    double yaw() const {
        return glm::length(glm::vec2(forward.x,forward.z))<.0001f ? 0. :
               std::atan2(double(forward.x),-double(forward.z));
    }

    bool follows(const Subject& next) const {
        return mode==next.mode && inside==next.inside && size==next.size;
    }

    Subject interpolate(const Subject& next,double mix,double seconds) const {
        if (!follows(next) || glm::distance(at,next.at)>650.*seconds+.25) return *this;
        auto result=*this;
        result.at=glm::mix(at,next.at,mix);
        const double heading=yaw()+mix*std::remainder(next.yaw()-yaw(),glm::two_pi<double>());
        result.forward={float(std::sin(heading)),0.f,-float(std::cos(heading))};
        return result;
    }
};

// All heights are measured from the recorded body, including over water,
// on a viaduct or high above a valley.
struct Framing {
    double behind,side,up,aim,travel;
};

inline Framing framing(Subject s) {
    const double n=std::max(1.,s.size);
    switch (s.mode) {
    case Mode::Walk:
        if (s.inside) return {1.8,.62,1.66,1.32,2.4};
        return {4.15,1.65,2.12,1.13,5.5};
    case Mode::Swim:return {4.2,2.,2.46,1.46,4.};
    case Mode::Bike:return {5.4,2.9,1.85,.64,9.};
    case Mode::Car:return {4.6+.77*n,2.5+.34*n,1.65+.25*n,.42,13.};
    case Mode::Boat:return {5.+n,3.8+.55*n,2.4+.3*n,.68+.13*n,12.+n};
    case Mode::Train:return {19.,24.,10.,2.,32.};
    case Mode::Fall:return {6.1,3.2,2.,.7,12.};
    case Mode::Canopy:return {11.6,6.1,4.7,3.6,13.};
    case Mode::Helicopter:return {17.,12.,6.8,1.2,38.};
    case Mode::Plane:return {14.+1.45*n,10.+.65*n,5.+.45*n,1.,65.+n};
    }
    return {};
}

// The initial composition is a pure function of recorded pose. A seek
// back to the same corner gives the same view regardless of frame rate.
// Manual travel stays in world space so the camera never spins on a turn.
class Follow {
    Subject last_{};
    glm::dvec3 delta_{};
    bool manual_=false;
    double yaw_=0.,pitch_=0.;
    float fov_=glm::radians(60.f);
    double height_=0.;

    // Inside a lift or against a wall, reducing the usual shoulder arm
    // can put the lens almost inside the recorded character. Search a
    // short arc for the closest unobstructed view before applying any
    // camera input. Only the recorded walls, never the live ones, count.
    template<class Clip>
    static glm::dvec3 indoor(glm::dvec3 target,glm::dvec3 desired,Clip& clip) {
        const auto room=[&](glm::dvec3 point) {
            const auto v=clip(target,point)-target;
            return std::hypot(v.x,v.z);
        };
        const double initial=room(desired);
        if (initial>=1.34) return desired;
        const auto arm=desired-target;
        const auto swing=[&](double angle) {
            const double c=std::cos(angle),s=std::sin(angle);
            return target+glm::dvec3(c*arm.x+s*arm.z,arm.y,c*arm.z-s*arm.x);
        };
        double reach=initial,best=0.;
        for (int step=1;step<=8 && reach<1.48;++step) {
            const double a=glm::pi<double>()*step/8.;
            for (double angle:{a,-a}) {
                const double d=room(swing(angle));
                if (d>reach+.04) { best=angle; reach=d; }
            }
        }
        return swing(best*(1.-glm::smoothstep(.72,1.34,initial)));
    }
public:
    double height() const { return height_; }

    template<class Clip>
    void place(Camera& out,const Subject& subject,const Controls& input,float dt,Clip clip) {
        if (!last_.follows(subject)) {
            delta_={};
            manual_=false;
        }
        last_=subject;
        const auto frame=framing(subject);
        const double heading=subject.yaw();
        const glm::dvec3 forward(std::sin(heading),0.,-std::cos(heading));
        const glm::dvec3 right(-forward.z,0.,forward.x);
        const auto target=subject.at+glm::dvec3(0.,frame.aim,0.);
        auto desired=subject.at-frame.behind*forward+frame.side*right+glm::dvec3(0.,frame.up,0.);
        if (manual_) desired=subject.at;
        else if (subject.inside) desired=indoor(target,desired,clip);
        if (std::isfinite(input.wheel))
            fov_=std::clamp(fov_*std::pow(.88f,input.wheel),glm::radians(12.f),glm::radians(90.f));
        const auto control=[](float x){ return std::isfinite(x) ? std::clamp(double(x),-1.,1.) : 0.; };
        const glm::dvec3 axes(control(input.right),control(input.up),control(input.forward));
        const double step=std::isfinite(dt) ? std::clamp(double(dt),0.,.125) : 0.;
        const double speed=step*frame.travel/std::max(1.,glm::length(axes));
        const double yaw=manual_ ? yaw_ : std::atan2(target.x-desired.x,desired.z-target.z);
        delta_+=speed*glm::dvec3(axes.x*std::cos(yaw)+axes.z*std::sin(yaw),axes.y,
                                 axes.x*std::sin(yaw)-axes.z*std::cos(yaw));
        const auto eye=clip(target,desired+delta_);
        out.place(eye);
        height_=eye.y-subject.at.y;
        if (!manual_ && glm::distance(eye,target)>.0001) {
            out.lookAt(target);
            yaw_=out.yaw;
            pitch_=out.pitch;
        }
        if (input.mouse!=glm::vec2(0) && std::isfinite(input.mouse.x) && std::isfinite(input.mouse.y)) {
            if (!manual_) delta_=eye-subject.at;
            manual_=true;
            yaw_=std::remainder(yaw_+double(input.mouse.x)*Camera::kMouseSensitivity,glm::two_pi<double>());
            pitch_-=double(input.mouse.y)*Camera::kMouseSensitivity;
        }
        out.yaw=float(yaw_);
        out.pitch=std::clamp(float(pitch_),-Camera::kMaxPitch,Camera::kMaxPitch);
        pitch_=out.pitch;
        out.fovY=fov_;
    }
};

}
