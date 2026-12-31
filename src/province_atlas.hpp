#pragma once

#include "continent.hpp"
#include "world_atlas.hpp"

#include <algorithm>
#include <cmath>

namespace town::province {

struct AtlasSheet {
    struct Symbol {
        Point position;
        unsigned rank; // strip, jet, widebody
    };
    Point centre{}, half{};
    int stride=1;
    bool fit=false;
    std::vector<Symbol> symbols;
    struct Town { Point position; int population; };
    std::vector<Town> cities;

    static int spacing(double mpp) {
        int step=1;
        while (step*span<28.*mpp) step*=2;
        return step;
    }
    bool covers(const atlas::Camera& view,Point size) const {
        return fit==view.full(size) && stride==spacing(view.mpp) &&
            glm::all(glm::lessThanEqual(glm::abs(view.centre-centre)+view.mpp*.5*size,half));
    }
    static AtlasSheet make(const RegionFrame& from,atlas::Camera view,Point size,
                           std::shared_ptr<const Continent> continent={}) {
        AtlasSheet sheet;
        sheet.centre=view.centre;
        sheet.fit=view.full(size);
        sheet.half=size*view.mpp*(sheet.fit ? .51 : .64);
        sheet.stride=spacing(view.mpp);
        const auto frames=planet(from.worldSeed);
        const auto first=Key(glm::floor((sheet.centre-sheet.half)/kChartSpan+.5));
        const auto last=Key(glm::floor((sheet.centre+sheet.half)/kChartSpan+.5));
        for (int z=first.y;z<=last.y;++z) for (int x=first.x;x<=last.x;++x) {
            const Point offset=Point(x,z)*kChartSpan;
            if (sheet.fit && !atlas::onSheet(from.origin+offset)) continue;
            const auto& f=frames[locate(from,offset).region];
            sheet.chart(f,offset,continent && continent->matches(f) ? continent.get() : nullptr);
        }
        std::stable_sort(sheet.symbols.begin(),sheet.symbols.end(),[](auto a,auto b){return a.rank<b.rank;});
        std::stable_sort(sheet.cities.begin(),sheet.cities.end(),[](auto a,auto b){return a.population>b.population;});
        return sheet;
    }

private:
    void chart(const RegionFrame& frame,Point offset,const Continent* continent) {
        const auto land=terrainBase(frame);
        const auto local=centre-offset;
        const auto first=cell(local-half),last=cell(local+half);
        const int radius=int(.5*kChartSpan/span);
        const auto begin=[&](int i) {return std::max(-radius,grid::floorDiv(i,stride)*stride);};
        for (int z=begin(first.y);z<=std::min(radius,last.y);z+=stride)
            for (int x=begin(first.x);x<=std::min(radius,last.x);x+=stride) {
                unsigned best=0;
                Point gate{};
                const int trials=std::min(5,stride*stride);
                for (int i=0;i<trials;++i) {
                    const Key k=Key(x,z)+sample(i);
                    if (stride>1 && land.shore(province::centre(k)) < -120000.) continue;
                    auto entry=continent ? continent->lookup(k) : nullptr;
                    Continent::Entry fresh{};
                    if (!entry) {
                        fresh.area=survey(land,k,false);
                        surveyFields(land,fresh.area,fresh.fields);
                    }
                    const auto& data=entry ? *entry : fresh;
                    if (stride==1) for (const auto& place:data.area.settlements)
                        cities.push_back({offset+place.centre,place.population});
                    for (const auto& f:data.fields) {
                        if (f.military) continue;
                        const unsigned rank=f.widebodyAirport()?3u:largeAirport(f)?2u:1u;
                        if (stride==1) symbols.push_back({offset+f.gate(),rank});
                        else if (rank>best) { best=rank; gate=offset+f.gate(); }
                    }
                    if (best>=2) break;
                }
                if (best) symbols.push_back({gate,best});
            }
    }
    Key sample(int i) const {
        if (stride<=2) return {i%stride,i/stride};
        if (!i) return Key(stride/2);
        return Key(stride/4)+Key((i-1)%2,(i-1)/2)*(stride/2);
    }
};

}
