#pragma once

#include "shadow.hpp"
#include "vehicle_draw.hpp"
#include <vector>

namespace shadow {

// The normal cache tolerates some camera motion. A large moving silhouette
// can travel several metres inside that interval, especially in the far map.
// Compare interpolated render poses with the poses that wrote each map.
struct VehicleCasters {
    struct Pose {
        glm::dvec3 centre;
        glm::mat4 body, gear;
        int kind;
        float radius;
        bool cockpit;

        bool matches(const Pose& other,float epsilon) const {
            if (kind!=other.kind || cockpit!=other.cockpit || glm::distance(centre,other.centre)>epsilon)
                return false;
            const auto still=[&](const auto& a,const auto& b) {
                for (int i=0;i<4;++i)
                    if (glm::length(a[i]-b[i])*(i<3 ? radius : 1.f)>epsilon) return false;
                return true;
            };
            return still(body,other.body) && still(gear,other.gear);
        }

        bool affects(int level,const Sample& view,const Cascade& map) const {
            const auto local=glm::vec3(centre-view.origin);
            // Close road vehicles need prompt self-shadow updates only in
            // the near map. Aircraft can cast into either map from above.
            if (kind<0 && (level || glm::distance(local,view.eye)>kSplits[1]+radius)) return false;
            if (glm::distance(local,view.eye)>kCasterReach+map.radius*2.f+radius) return false;
            const auto xy=glm::vec2(map.viewProj*glm::vec4(local,1.f));
            return glm::all(glm::lessThanEqual(glm::abs(xy),glm::vec2(1.f+radius/map.radius)));
        }
    };
    std::vector<Pose> current;
    std::array<std::vector<Pose>,kCascades> stamped;

    // Include wings, fin, and the complete landing gear. A rotating prop
    // alone does not force the entire static environment to redraw.
    float aircraft(const AircraftDraw& a) {
        const float radius=a.craft==gen::Craft::Widebody ? 39.f : 15.f;
        current.push_back({a.origin,a.joints[0],a.joints[2],int(a.craft),radius,a.cockpit});
        return radius;
    }
    void car(const VehicleDraw& c,const glm::mat4& body,float radius) {
        if (c.cockpit || c.model==gen::Model::FreightTrailer)
            current.push_back({c.origin,body,glm::mat4(1),-1-int(c.model),radius,c.cockpit});
    }

    bool moved(int level,const Sample& view,const Cascade& map) const {
        const auto& prior=stamped[level];
        std::size_t n=0;
        for (const auto& pose:current) if (pose.affects(level,view,map)) {
            if (n>=prior.size() || !pose.matches(prior[n++],.025f*map.texelWorld)) return true;
        }
        // Also clear the old silhouette immediately on departure or despawn.
        return n!=prior.size();
    }

    void stamp(int level,const Sample& view,const Cascade& map) {
        auto& prior=stamped[level];
        prior.clear();
        for (const auto& pose:current) if (pose.affects(level,view,map)) prior.push_back(pose);
    }
};
}
