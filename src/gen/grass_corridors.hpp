#pragma once

#include "airfields.hpp"
#include "grid.hpp"
#include "roads.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace gen {

// The 4 m grass blocks already identify road edges. Keep the contributing
// segments as well so each tuft only checks the nearby pieces of pavement.
class GrassCorridors {
public:
    static constexpr int blocks=64;
    static constexpr double step=grid::kCellSize/blocks,reach=.75*step,edge=.30;

    GrassCorridors(glm::dvec2 origin,std::span<const town::Road* const> roads,
                   std::span<const town::Airfield> fields,std::span<std::uint8_t> mask) {
        const auto centre=origin+.5*grid::kCellSize;
        for (const auto& a:fields)
            if (a.paved(centre,reach+.708*grid::kCellSize)) fields_.push_back(&a);
        first_.fill(-1);
        for (const auto* road:roads) {
            const double half=road->halfCorridor();
            const auto pad=half+reach+edge+.001;
            for (std::size_t k=1;k<road->pts.size();++k) {
                const auto a=road->pts[k-1],b=road->pts[k];
                const auto lo=glm::max(glm::ivec2(0),glm::ivec2(glm::floor((glm::min(a,b)-pad-origin)/step)));
                const auto hi=glm::min(glm::ivec2(blocks-1),glm::ivec2(glm::floor((glm::max(a,b)+pad-origin)/step)));
                int line=-1;
                for (int j=lo.y;j<=hi.y;++j) for (int i=lo.x;i<=hi.x;++i) {
                    const auto slot=std::size_t(j*blocks+i);
                    if (!mask[slot]) continue;
                    const auto p=origin+(glm::dvec2(i,j)+.5)*step;
                    const double d=town::segmentDistance(p,a,b)-half;
                    if (d>=reach+edge) continue;
                    if (d<-reach) {
                        mask[slot]=0;
                        continue;
                    }
                    // Every grass root stays inside its original block.
                    // Even its farthest corner is closer than reach.
                    if (line<0) {
                        line=int(lines_.size());
                        lines_.push_back({a,b,half+edge});
                    }
                    mask[slot]|=2;
                    links_.push_back({line,first_[slot]});
                    first_[slot]=int(links_.size())-1;
                }
            }
        }
    }

    bool clear(std::size_t slot,glm::dvec2 p) const {
        for (int i=first_[slot];i>=0;i=links_[i].previous) {
            const auto& segment=lines_[links_[i].line];
            if (town::segmentDistance(p,segment.a,segment.b)<=segment.width) return false;
        }
        return true;
    }

    bool paved(glm::dvec2 p) const {
        for (const auto* field:fields_) if (field->paved(p,reach)) return true;
        return false;
    }

private:
    struct Line { glm::dvec2 a,b; double width; };
    struct Link { int line,previous; };
    std::array<int,blocks*blocks> first_;
    std::vector<Line> lines_;
    std::vector<Link> links_;
    std::vector<const town::Airfield*> fields_;
};

} // namespace gen
