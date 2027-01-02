#include "province_survey.hpp"
#include "city_contours.hpp"
#include "continent.hpp"
#include "crosstown.hpp"
#include "province_coast.hpp"
#include "province_routes.hpp"
#include "province_towns.hpp"
#include "plan.hpp"
#include "plan_sites.hpp"
#include "road_components.hpp"
#include "road_finalize.hpp"
#include "survey.hpp"
#include "river_access.hpp"

#include <unordered_set>

namespace town {

void Plan::buildProvinces(Survey* survey) {
    const auto* chart=survey ? survey->continent.get() : nullptr;
    auto areas=province::windowSurvey(island_,frame_,airfields_,chart);
    const auto contours=[&](const province::Plains& plains) {
        return std::make_shared<const terrain::CityContours>(areas,airfields_,&plains,&island_);
    };
    island_.setCityContours(chart && chart->matches(frame_) ? contours(chart->plains()) :
                            contours(province::Plains(island_)));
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
    crosstown::add(*this,roads_);
    if (!frame_.desert()) waterfronts_.buildCoast(*this,island_,roads_,plots_);
    nodeCrossings(roads_,false);
    finalizeRoads(roads_,island_,towns_.size());
    addRiverBridges(roads_,island_);
    addInterchanges(roads_,*this);
    province::surveyLevels(roads_);
    if (survey) survey->advance(Survey::Phase::Rail);
    province::buildRail(*this,areas,island_,rail_,localRail_,sites_->expressRoutes);
    for (int i=0;i<int(hoods_.size());++i) if (hoods_[i].village) {
        const auto tile=layoutAt(hoods_[i].centre);
        villageIndex_.emplace(grid::pack(tile.x,tile.y),i);
    }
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

void Plan::planRiverSites() {
    if (island_.desert() || island_.jungle()) return;
    const auto add=[&](glm::dvec2 centre,glm::dvec2 front) {
        const auto hit=island_.watershed().sample(centre);
        if (!hit || hit->depth<=0.) return;
        const RiverSite site{centre-front*hit->halfWidth,front};
        const auto cell=layoutAt(site.meadow());
        if (riverByTile_.emplace(grid::pack(cell.x,cell.y),riverSites_.size()).second)
            riverSites_.push_back(site);
    };
    for (const auto& t:towns_) if (t.riverCentre)
        add(*t.riverCentre,glm::normalize(*t.riverCentre-t.centre));

    if (!frame_.streaming) return;
    const auto before=roads_.roads.size();
    river_access::survey(*this,*runs_,sites_->expressRoutes,[&](const RiverSite& site,std::vector<glm::dvec2> path) {
        const auto cell=layoutAt(site.meadow());
        if (!riverByTile_.emplace(grid::pack(cell.x,cell.y),riverSites_.size()).second) return;
        riverSites_.push_back(site);
        RoadNet::Box bounds;
        for (const auto p:path) {
            bounds.lo=glm::min(bounds.lo,p);
            bounds.hi=glm::max(bounds.hi,p);
        }
        roads_.lo=glm::min(roads_.lo,bounds.lo);
        roads_.hi=glm::max(roads_.hi,bounds.hi);
        roads_.bounds.push_back(bounds);
        roads_.roads.push_back({RoadKind::Collector,4.4,0.,-1,true,std::move(path),2,-1});
        roads_.roads.back().dirt=true;
        roadAccess_.push_back(true);
    });
    if (roads_.roads.size()!=before) runs_=std::make_shared<RoadRuns>(roads_);
}

}
