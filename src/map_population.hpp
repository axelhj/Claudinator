#pragma once

#include "continent.hpp"
#include <algorithm>
#include <mutex>

namespace town::province {

// A city label includes its wider commuting area. It must not enlarge the
// street plan or change which settlements get runways. Choose up to five
// exceptional centres in a stable order independent of the visible map.
inline int mapPopulation(const terrain::Island& land,Point at,int residents) {
    if (residents<60000) return residents;
    const auto normal=int(std::lround((15./7.)*residents));
    if (residents<1430000 || !land.regional() || land.jungle()) return normal;
    struct Record { std::uint64_t seed; std::vector<Key> capitals; };
    static std::mutex guard;
    static std::vector<Record> cache;
    const auto k=cell(at);
    const auto isCapital=[&](const Record& r) {
        return std::find(r.capitals.begin(),r.capitals.end(),k)!=r.capitals.end();
    };
    {
        const std::lock_guard lock(guard);
        for (const auto& record:cache) if (record.seed==land.seed())
            return isCapital(record) ? 6000000 : normal;
    }
    Record record{land.seed(),{}};
    constexpr int side=Continent::side,n=side*side;
    // 2 is coprime to this odd grid. A stride across rows distributes
    // exceptional cities around the continent even in a dense region.
    const int first=int(land.seed()%n);
    for (int i=0;i<n && record.capitals.size()<5;++i) {
        const int j=(first+i*(side*3+2))%n;
        const Key key=Key(j%side,j/side)-Continent::radius;
        const auto area=survey(land,key,false);
        if (std::any_of(area.settlements.begin(),area.settlements.end(),
            [](const auto& city){return city.population>=1430000;})) record.capitals.push_back(key);
    }
    const std::lock_guard lock(guard);
    if (cache.size()>=24) cache.erase(cache.begin());
    cache.push_back(record);
    return isCapital(record) ? 6000000 : normal;
}

}
