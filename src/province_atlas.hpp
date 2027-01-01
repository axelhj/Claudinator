#pragma once

#include "continent.hpp"
#include "map_population.hpp"
#include "rng.hpp"
#include "world_atlas.hpp"

#include <algorithm>
#include <cmath>
#include <stop_token>

namespace town::province {

struct AtlasSheet {
    struct Symbol {
        Point position;
        unsigned rank; // 1 strip, 2 jet, 3 widebody, 4 military
    };
    Point centre{}, half{};
    int stride=1;
    bool fit=false;
    std::vector<Symbol> symbols;
    struct Town { Point position; int population,display=0; };
    std::vector<Town> cities;

    // A wide pan can revisit thousands of the same districts. Keep
    // just their settled places and public gates, relative to their
    // charts. The map passes the same table between consecutive
    // queries. Only one background query reads or writes it at a time.
    class Cache {
        struct Marks {
            std::uint64_t seed=0;
            int index=-1;
            std::vector<Town> cities;
            std::vector<Symbol> fields;
        };
        std::vector<Marks> cells_;
    public:
        // One slot per visited district up to the fixed limit. A
        // collision just replaces a district, including its world key.
        explicit Cache(unsigned count=8192):cells_(std::max(1u,count)) {}

        const auto& surveyCell(const terrain::Island& land,const Continent* continent,unsigned id,Key k) {
            constexpr int side=Continent::side,r=Continent::radius;
            const int index=(int(id)*side+k.y+r)*side+k.x+r;
            auto& out=cells_[index%cells_.size()];
            if (out.seed==land.seed() && out.index==index) return out;
            auto entry=continent ? continent->lookup(k) : nullptr;
            Continent::Entry fresh{};
            if (!entry) {
                fresh.area=survey(land,k,false);
                surveyFields(land,fresh.area,fresh.fields);
            }
            const auto& data=entry ? *entry : fresh;
            out.index=index;
            out.seed=land.seed();
            out.cities.clear();
            out.fields.clear();
            out.cities.reserve(data.area.settlements.size());
            out.fields.reserve(data.fields.size());
            for (const auto& place:data.area.settlements)
                out.cities.push_back({place.centre,place.population});
            for (const auto& f:data.fields)
                out.fields.push_back({f.gate(),f.military?4u:f.widebodyAirport()?3u:largeAirport(f)?2u:1u});
            return out;
        }
    };

    static int spacing(double mpp) {
        int step=1;
        while (step*span<28.*mpp) step*=2;
        return step;
    }
    bool covers(const atlas::Camera& view,Point size) const {
        return fit==view.full(size) && stride==spacing(view.mpp) &&
            glm::all(glm::lessThanEqual(glm::abs(view.centre-centre)+view.mpp*.5*size,half));
    }
    bool relevant(const atlas::Camera& view,Point size) const {
        return fit==view.full(size) && stride==spacing(view.mpp) &&
            glm::all(glm::lessThan(glm::abs(view.centre-centre),half+view.mpp*.5*size));
    }
    static AtlasSheet viewport(atlas::Camera view,Point size) {
        AtlasSheet sheet;
        sheet.centre=view.centre;
        sheet.fit=view.full(size);
        sheet.half=size*view.mpp*(sheet.fit ? .51 : .64);
        sheet.stride=spacing(view.mpp);
        return sheet;
    }
    static AtlasSheet make(const RegionFrame& from,atlas::Camera view,Point size,
                           std::shared_ptr<const Continent> continent={},std::shared_ptr<Cache> cache={},
                           std::stop_token stop={}) {
        if (!cache) cache=std::make_shared<Cache>(1);
        auto sheet=viewport(view,size);
        const auto frames=planet(from.worldSeed);
        const auto first=Key(glm::floor((sheet.centre-sheet.half)/kChartSpan+.5));
        const auto last=Key(glm::floor((sheet.centre+sheet.half)/kChartSpan+.5));
        for (int z=first.y;z<=last.y;++z) for (int x=first.x;x<=last.x;++x) {
            const Point offset=Point(x,z)*kChartSpan;
            if (sheet.fit && !atlas::onSheet(from.origin+offset)) continue;
            const auto& f=frames[locate(from,offset).region];
            if (stop.stop_requested()) return {};
            sheet.chart(f,offset,*cache,continent && continent->matches(f) ? continent.get() : nullptr,stop);
        }
        if (stop.stop_requested()) return {};
        std::stable_sort(sheet.symbols.begin(),sheet.symbols.end(),[](auto a,auto b){return a.rank<b.rank;});
        std::stable_sort(sheet.cities.begin(),sheet.cities.end(),[](auto a,auto b){return a.population>b.population;});
        return sheet;
    }

private:
    void chart(const RegionFrame& frame,Point offset,Cache& cache,const Continent* continent,std::stop_token stop) {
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
                    if (stop.stop_requested()) return;
                    const Key k=Key(x,z)+sample(i);
                    if (k.x>radius || k.y>radius) continue;
                    if (stride>1 && land.shore(province::centre(k)) < -120000.) continue;
                    const auto& marks=cache.surveyCell(land,continent,frame.id,k);
                    if (stride==1) for (const auto& place:marks.cities)
                        cities.push_back({offset+place.position,place.population,
                                          mapPopulation(land,place.position,place.population)});
                    for (const auto& f:marks.fields) {
                        if (stride==1) symbols.push_back({offset+f.position,f.rank});
                        else if (f.rank>best && (f.rank!=4 || (rng::hash(land.seed(),0x41B,k.x,k.y)%3==0))) {
                            best=f.rank;
                            gate=offset+f.position;
                        }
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
