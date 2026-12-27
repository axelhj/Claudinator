#pragma once
#include "gen/plants.hpp"

namespace tree_batch {
// A draw can span visible chunks only when the exact slice of the same
// mesh is used and the instances are consecutive in this cell's buffer.
struct Draw {
    gen::Model model{};
    int lod = 0, mode = 0;
    float edge = 0;
    std::uint32_t first = 0, indices = 0;
    bool operator==(const Draw&) const = default;
    bool sameUniforms(const Draw& other) const {
        return (lod==1)==(other.lod==1) && mode==other.mode && edge==other.edge;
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
