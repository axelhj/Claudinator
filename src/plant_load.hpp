#pragma once

#include "gen/plants.hpp"

#include <array>
#include <cstdint>
#include <cstdio>

// Count submitted work after frustum/occlusion tests and range merging.
// A plant crossing a detail boundary may cost several submissions. Keep
// those visible, and distinguish them from the number of unique plants.
struct PlantLoad {
    enum Pass { Solid, Alpha, Shadows, PassCount };
    enum Layer { Trunks, Close, Atlas, Distant, Shade, Shrubs, Grasses, ForestFloor, Other, LayerCount };
    struct Work {
        std::uint32_t batches=0,instances=0;
        std::uint64_t triangles=0;
    };
    std::array<std::array<Work,PassCount>,LayerCount> layers{};

    static Layer layer(gen::Model model,int lod) {
        if (gen::hasImpostor(model)) return lod<0 ? Close : lod==0 ? Trunks : lod==1 ? Atlas : Distant;
        if (gen::groundDetail(model)) return ForestFloor;
        if (gen::isGrass(model)) return Grasses;
        if (gen::shrub(model)) return Shrubs;
        return Other;
    }
    void add(Pass pass,Layer layer,std::uint32_t indices,std::uint32_t count) {
        auto& work=layers[layer][pass];
        ++work.batches;
        work.instances+=count;
        work.triangles+=std::uint64_t(indices/3)*count;
    }
    void print() const {
        constexpr std::array labels{"tree meshes","crown detail","near atlas","far atlas",
                                    "footprints","shrubs","grass & crops","forest floor","parked & props"};
        static_assert(labels.size()==LayerCount);
        std::printf("last frame submissions (draws / instances / triangles)       opaque                       alpha                      shadows\n");
        for (std::size_t i=0;i<layers.size();++i) {
            const auto& row=layers[i];
            if (!(row[Solid].batches || row[Alpha].batches || row[Shadows].batches)) continue;
            std::printf("  %-16s",labels[i]);
            for (const auto& cell:row) std::printf(" %5u / %7u / %9llu",cell.batches,cell.instances,
                                                     static_cast<unsigned long long>(cell.triangles));
            std::printf("\n");
        }
    }
};
