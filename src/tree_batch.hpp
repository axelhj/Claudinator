#pragma once
#include "gen/plants.hpp"
#include "cull.hpp"
#include <algorithm>

namespace tree_batch {
// Nearby opaque cutouts can reject most of a distant canopy. Leave the
// alpha phases in submission order, including their projected shadows.
template<class Batches,class Visit>
void ordered(const Batches& cells,glm::dvec3 eye,bool alpha,const Visit& visit) {
    if (alpha || cells.size()<2) {
        for (const auto& cell:cells) visit(cell);
        return;
    }
    struct Item {
        float distance;
        const typename Batches::value_type* cell;
    };
    std::vector<Item> order;
    order.reserve(cells.size());
    for (const auto& cell:cells) {
        const auto local=glm::vec3(eye-cell.second.origin);
        const auto& bounds=cell.second.bounds;
        const auto d=local-glm::clamp(local,bounds.min,bounds.max);
        order.push_back({glm::dot(d,d),&cell});
    }
    std::sort(order.begin(),order.end(),[](const auto& a,const auto& b) {
        return a.distance==b.distance ? a.cell->first<b.cell->first : a.distance<b.distance;
    });
    for (const auto& item:order) visit(*item.cell);
}

inline constexpr int kCloseMesh = -1, kInsideMesh = -2;
struct Band {
    float full, end;
    bool visible(glm::vec3 d,int phase) const {
        const float d2=glm::dot(d,d);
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
inline float rootRadius(gen::Model model, gen::TreeLook look) {
    const float width=look.young() ? .55f : look.old() ? 1.09f : 1.f;
    return (model<gen::Model::GrandHardwood ? 3.65f : 7.7f)*width;
}

// Include both the woodland ring and the displaced penumbra from pbr.vert.
inline cull::Aabb projectorBounds(cull::Aabb bounds,float radius,glm::vec3 light) {
    const glm::vec3 shift=-1.68f*radius*glm::vec3(light.x,0.f,light.z)/light.y;
    const auto margin=radius*glm::vec3(2.14f,1.06f,2.14f);
    return {bounds.min-margin+glm::min(shift,glm::vec3(0)), bounds.max+margin+glm::max(shift,glm::vec3(0))};
}

inline constexpr glm::vec2 kSnagFade{850.f,1250.f};
inline bool needsGroups(int phase, glm::vec3 eye, glm::vec3 lo, glm::vec3 hi,
                        float farEdge, float canopyStart, float canopyEnd, bool drawSnags=false) {
    const auto closest = eye-glm::clamp(eye,lo,hi);
    const float run2 = closest.x*closest.x + closest.z*closest.z;
    if (run2 <= 450.f*450.f) return true;
    const auto range2 = glm::dot(closest,closest);
    if (drawSnags && range2 < kSnagFade.y*kSnagFade.y) return true;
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
        return lod==other.lod
            && mode==other.mode && edge==other.edge;
    }
};

// indexedCell puts leaves between the opaque and translucent ranges.
// Grass can draw only a slice of this block. Keep impostors and other
// blended materials on their own pipeline even in the opaque pass.
template<class Emit>
void foliageParts(Draw draw, std::uint32_t opaque, std::uint32_t translucent, const Emit& emit) {
    const auto end=draw.first+draw.indices;
    if (end<=opaque || end>translucent) {
        emit(draw,false);
        return;
    }
    if (draw.first<opaque) {
        auto wood=draw;
        wood.indices=opaque-draw.first;
        emit(wood,false);
        draw.first=opaque;
        draw.indices=end-opaque;
    }
    emit(draw,true);
}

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
