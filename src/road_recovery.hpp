#pragma once

#include <glm/glm.hpp>

#include <deque>
#include <optional>

namespace town { class Plan; }
namespace phys { class Vehicle; }

// Keep a second of confirmed road travel. Losing contact freezes the last
// mature sample, so a bounce across the verge cannot replace a safe return.
class RoadRecovery {
public:
    struct Pose {
        glm::dvec3 position;
        glm::vec3 forward;
    };

    void update(const town::Plan& plan,const phys::Vehicle& car,double time);
    bool matches(const phys::Vehicle& car) const;
    void rebind(const phys::Vehicle& car);

    void observe(double time,std::optional<Pose> sample) {
        if (!sample) {
            recent_.clear();
            return;
        }
        if (!safe) safe=sample;
        recent_.push_back({time,*sample});
        while (!recent_.empty() && recent_.front().time<=time-1.) {
            safe=recent_.front().pose;
            recent_.pop_front();
        }
    }

    std::optional<Pose> safe, pending;
private:
    struct Point { double time; Pose pose; };
    std::deque<Point> recent_;
    double next_=0.;
    unsigned body_=~0u;
};
