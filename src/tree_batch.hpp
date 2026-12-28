#pragma once
#include "gen/plants.hpp"

namespace tree_batch {
// Two separately batched layers add detail to the shared 3D scaffold.
// CPU and GPU both use distance to the tree's vertical extent for these
// layers. Flying far above a root need not submit thousands of tiny leaves.
inline constexpr int kCloseMesh = -1, kInsideMesh = -2;
struct Band {
    float full, end;
    bool visible(glm::vec3 d,int phase) const {
        const float d2=glm::dot(d,d);
        // Straddle the shader's .999 opaque boundary to allow for rounding.
        const float solid=full+.025f*(end-full);
        return phase<0 ? d2<solid*solid : phase==0 && d2>=full*full && d2<end*end;
    }
};
inline constexpr Band kClose{20.f,24.f}, kInside{7.f,9.f};
inline constexpr Band overlay(int lod) { return lod==kInsideMesh ? kInside : kClose; }
inline glm::vec3 toCrown(glm::vec3 d,float height) {
    d.y-=glm::clamp(d.y,0.f,height);
    return d;
}
// Keep the base tree in full 3D by horizontal distance through 100 m AGL,
// then smoothly relinquish it to the cached overhead and side views.
inline float flightBlend(float aboveGround) {
    return glm::smoothstep(100.f,115.f,aboveGround);
}
struct CrownRange {
    float flight, nearEnd;
    // Keep this projection in sync with pbr.vert for both bounds and roots.
    glm::vec3 project(glm::vec3 delta) const {
        delta.y=flight*glm::max(nearEnd,glm::abs(delta.y));
        return delta;
    }
};
// The cell bounds include all tree cards and the roots. Beyond the last
// mesh fade, phase 2 can only contain footprints. Below the elevation fade,
// phase 1 has no overhead view and phase 0 only fades into terrain.
inline bool needsGroups(int phase, glm::vec3 eye, glm::vec3 lo, glm::vec3 hi,
                        float farEdge, float canopyStart, float canopyEnd) {
    const auto closest = eye-glm::clamp(eye,lo,hi);
    const float run2 = closest.x*closest.x + closest.z*closest.z;
    // Shrubs, grass, vehicles and props have their own horizontal cutoffs.
    if (run2 <= 450.f*450.f) return true;
    const auto range2 = glm::dot(closest,closest);
    if (range2 >= canopyEnd*canopyEnd) return false;
    if (phase < 0 || run2 <= farEdge*farEdge) return true;
    if (phase == 2) return false;
    const float rise = glm::max(eye.y-lo.y,0.f);
    if (3.f*rise*rise >= run2) return true;
    if (phase == 1) return false;
    const auto extent = glm::max(glm::abs(eye-lo),glm::abs(eye-hi));
    return glm::dot(extent,extent) >= canopyStart*canopyStart;
}

// A draw can span visible chunks only when the exact slice of the same
// mesh is used and the instances are consecutive in this cell's buffer.
struct Draw {
    gen::Model model{};
    int lod = 0, mode = 0;
    float edge = 0;
    std::uint32_t first = 0, indices = 0;
    bool operator==(const Draw&) const = default;
    bool sameUniforms(const Draw& other) const {
        if (lod<0 || other.lod<0) return lod==other.lod && model==other.model && mode==other.mode;
        return (lod==1)==(other.lod==1)
            && mode==other.mode && edge==other.edge;
    }
};

struct Batch {
    Draw draw;
    std::uint32_t start = 0, count = 0;

    template<class Emit>
    void append(Draw next, std::uint32_t index, std::uint32_t size, const Emit& emit) {
        if (count && (draw!=next || start+count!=index)) flush(emit);
        if (!count) {
            start=index;
            draw=next;
        }
        count+=size;
    }

    template<class Emit>
    void flush(const Emit& emit) {
        if (count) emit(draw,start,count);
        count=0;
    }
};
}
