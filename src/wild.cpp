#include "wild.hpp"
#include "province_survey.hpp"
#include "terrain_outer.hpp"

#include "noise.hpp"
#include "geography.hpp"
#include "rng.hpp"

#include <algorithm>

namespace town {

Land landAt(const terrain::Island& island, const RoadNet& roads, glm::dvec2 p) {
                                                                                               
    const std::uint64_t s = rng::hash(island.seed(), 0x3D1D);
    const bool wild=island.regional() && province::wilderness(island,p);
    const double farms=island.regional() ? terrain::geography::at(island.seed(),p).farms : 1.;
    double wander = 2.0;                                  
    Land land;
    land.cultivation = 0.0;
    // Even in a wilderness region allow cultivated belts around towns.
    for (std::size_t t = 0; t < roads.towns.size(); ++t) {
        const RoadNet::Box& b = roads.towns[t];
        if (b.empty()) continue;
        const double belt=island.regional() ? kFarmBelt*kTownBelt*(1.55+farms) :
                          t==0 ? kFarmBelt : kFarmBelt*kTownBelt;
        const double out = glm::length(glm::max(glm::max(b.lo - p, p - b.hi), glm::dvec2(0.0)));
        if (out < belt * 0.4 - 300.0) return {};                                          
        if (out > belt * 1.6 + 300.0) continue;
        if (wander > 1.5) wander = noise::fbm(s, p / 1800.0, 3);
        const double edge = belt * (1.0 + 0.6 * wander);
        land.cultivation = std::max(land.cultivation, 1.0 - glm::smoothstep(edge - 300.0, edge + 300.0, out));
    }
    const terrain::Sample t = island.sample(p);


    const double height=t.height-(island.regional() && t.height>110. && (!wild || land.cultivation>0.) ?
        terrain::outer::plateLevel(island.seed(),p,t.shore,terrain::outer::province(island.seed(),p)):0.);
    // Irrigate broad rolling ground as well as the coastal lowlands.
    // The local relief above a plateau matters more than sea altitude.
    const double range=island.regional() ? 1.+.87*farms : 1.;
    if (!wild && height < 160.0*range && t.shore > 100.0 && (island.regional() || glm::dot(p, p) > 80000.0 * 80000.0)) {
        const double activity = noise::fbm(rng::hash(island.seed(), 0xC012), p / 16400.0, 3);
        const double soil = activity + 0.42 * noise::fbm(s + 4, p / 2850.0, 3);
        const double bias=island.regional() ? .24*(farms-.15) : 0.;
        const double fields=glm::smoothstep(.03,.25,soil+bias-(island.jungle() ? .24 : 0.)) *
                            (island.regional()?1.:glm::smoothstep(80000.,110000.,glm::length(p)));
        land.cultivation = std::max(land.cultivation, fields);
    }
    land.cultivation *= 1.0 - glm::smoothstep(.3,.7,t.weight[std::size_t(terrain::Landscape::Mountains)]/std::sqrt(range));
    land.cultivation *= 1.0 - 0.6 * glm::smoothstep(0.5, 0.9, t.weight[std::size_t(terrain::Landscape::Hills)]);
    land.cultivation *= 1.0 - glm::smoothstep(110.,200.,height/range);
    if (land.cultivation >= 1.0) return land;
    const double n = noise::fbm(s + 1, p / 1500.0, 3) + 0.25 * noise::fbm(s + 2, p / 400.0, 2);
    land.heath = glm::smoothstep(0.1, 0.25, n + 0.35 * glm::smoothstep(120.0, 400.0, t.height)) * (1.0 - land.cultivation);
    if (island.jungle()) land.heath*=.12;
    return land;
}

}                   
