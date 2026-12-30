#include "province_survey.hpp"
#include "province_coast.hpp"
#include "province_routes.hpp"
#include "province_towns.hpp"
#include "plan.hpp"
#include "plan_sites.hpp"
#include "road_components.hpp"
#include "road_finalize.hpp"
#include "survey.hpp"

#include <unordered_set>

namespace town {

void Plan::buildProvinces(Survey* survey) {
    auto areas=province::windowSurvey(island_,frame_.province,airfields_);
    for (const auto& field:airfields_) {
        island_.level(field.pad());
        if (field.widebodyAirport()) island_.level(field.crossPad());
    }
    sites_=std::make_shared<PlanSites>(airfields_,harbours_,800.);
    if (survey) survey->advance(Survey::Phase::Roads);
    province::buildTowns(*this,areas,metro_,roads_,hoods_,towns_,plots_);
    if (survey) survey->advance(Survey::Phase::Villages);
    for (const auto& area:areas) for (int id:area.airfields) {
        auto& f=airfields_[id];
        double best=1.e10;
        for (const auto& t:area.settlements) {
            const auto d=glm::distance(f.centre,t.centre);
            if (t.town>=0 && d<best) best=d,f.town=t.town;
        }
    }
    province::buildRoutes(*this,areas,island_,roads_);
    province::buildPorts(*this,areas,island_,roads_,harbours_);
    if (!harbours_.empty()) sites_=std::make_shared<PlanSites>(airfields_,harbours_,800.);
    nodeCrossings(roads_,false);
    finalizeRoads(roads_,island_,towns_.size());
    addRiverBridges(roads_,island_);
    province::installFlyovers(*this,roads_);
    province::surveyLevels(roads_);
    if (survey) survey->advance(Survey::Phase::Rail);
    province::buildRail(*this,areas,island_,rail_,localRail_,sites_->expressRoutes);
    for (int i=0;i<int(hoods_.size());++i) if (hoods_[i].village) {
        const auto tile=layoutAt(hoods_[i].centre);
        villageIndex_.emplace(grid::pack(tile.x,tile.y),i);
    }
    // A continuation into a neighbouring region counts as access even
    // when the next port on the route falls outside this planning window.
    RoadComponents network(roads_);
    std::unordered_set<std::size_t> access;
    const auto include=[&](glm::dvec2 p) {
        if (const auto group=network.rootAt(p)) access.insert(*group);
    };
    for (const auto& area:areas) for (const auto& outlet:area.outlets) include(outlet.at);
    for (const auto& field:airfields_) include(field.gate());
    for (const auto& port:harbours_) include(port.gate());
    for (std::size_t i=0;i<roads_.roads.size();++i)
        roadAccess_.push_back(access.contains(network.root(i)));
}

} // namespace town
