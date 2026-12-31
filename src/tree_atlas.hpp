#pragma once

#include "gen/plants.hpp"
#include "vertex_pack.hpp"

#include <algorithm>
#include <array>
#include <span>

namespace tree_batch {

// A single atlas draw can cross species. Keep the original packed vertex
// values, including the tighter trapezoid UVs and the palm's frond anchor.
// The near card has the same extents but a rectangular side.
struct AtlasFrame {
    glm::vec4 profile{}, sides{}, top{}, anchor{};
};

inline AtlasFrame atlasFrame(const pack::Mesh& mesh) {
    const auto at=[&](int i) { return pack::unpack(mesh.vertices.at(mesh.indices.at(i))); };
    const auto lo=at(0),hi=at(2),top=at(6);
    return {{lo.pos.x,hi.pos.x,lo.pos.y,hi.pos.y},
            {lo.uv.x,at(1).uv.x,hi.uv.x,at(5).uv.x},
            {-top.pos.x,top.pos.y,0.f,0.f},{lo.color,0.f}};
}

using AtlasFrames=std::array<AtlasFrame,gen::kFirstBush>;
using AtlasEnds=std::array<std::uint32_t,gen::kFirstBush>;

// Model groups form a sorted prefix. Missing species share the preceding
// limit, so four comparisons select the first exclusive end above a root.
inline AtlasEnds atlasEnds(std::span<const gen::InstanceGroup> groups) {
    AtlasEnds ends{};
    for (const auto& group:groups) {
        if (!gen::hasImpostor(group.model)) break;
        ends[int(group.model)]=group.first+group.count;
    }
    for (int i=1;i<gen::kFirstBush;++i) ends[i]=std::max(ends[i-1],ends[i]);
    return ends;
}

template<class Table>
void atlasTable(Table& table,const AtlasFrames& frames,const AtlasEnds& ends) {
    static_assert(std::tuple_size_v<Table> == 4*gen::kFirstBush);
    for (int i=0;i<gen::kFirstBush;++i) {
        table[i*4].value=frames[i].profile;
        table[i*4+1].value=frames[i].sides;
        table[i*4+2].value=frames[i].top;
        table[i*4+3].value={glm::vec3(frames[i].anchor),float(ends[i])};
    }
}

}
