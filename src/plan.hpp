                                                                                          
                                                                                            
                                      
#pragma once

#include "abandoned.hpp"
#include "airfields.hpp"
#include "city_plan.hpp"
#include "country_roads.hpp"
#include "fields.hpp"
#include "grid.hpp"
#include "harbour.hpp"
#include "lakes.hpp"
#include "layout.hpp"
#include "metro.hpp"
#include "neighbourhood.hpp"
#include "news.hpp"
#include "plots.hpp"
#include "precinct.hpp"
#include "railway.hpp"
#include "local_rail.hpp"
#include "regions.hpp"
#include "roads.hpp"
#include "showrooms.hpp"
#include "terrain.hpp"
#include "towns.hpp"
#include "tracks.hpp"
#include "wild.hpp"
#include "waterfront.hpp"

#include <cstdint>
#include <array>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace gen::greenway { struct Bed; }

namespace town {

                                                                     
                                                                     
struct MetroPark {
    glm::dvec2 centre;
    glm::dvec2 along;
    glm::dvec2 radius;
    std::size_t metro;
    std::vector<glm::dvec2> promenade{};
    std::optional<glm::dvec2> pitch{};
    static constexpr glm::dvec2 pitchHalf{24., 14.};
    bool onPitch(glm::dvec2 p, double room = 0.) const {
        if (!pitch) return false;
        const auto d = p - *pitch;
        return std::abs(glm::dot(d, along)) <= pitchHalf.x + room &&
               std::abs(glm::dot(d, glm::dvec2(-along.y, along.x))) <= pitchHalf.y + room;
    }
    float coverage(glm::dvec2 p) const;
};

struct ParkAtlas {
    static constexpr int kSide = 512;
    std::vector<glm::vec4> bounds;                                           
    std::vector<std::uint8_t> coverage;                                                      
};

inline constexpr std::array<float,4> kEntries{-36,-26,29,39};
struct RoadStop {
    glm::dvec2 centre,front;
    std::size_t road,segment;
    float base,footing;
    std::array<float,4> joins;
    int fallbackFor=-1;
    bool contains(glm::dvec2 q,double margin=0.) const {
        const auto d=q-centre;
        return std::abs(glm::dot(d,front))<23.+margin &&
               std::abs(d.x*front.y-d.y*front.x)<43.+margin;
    }
};

struct Outpost {
    glm::dvec2 centre, front;
    std::uint64_t seed;
    double setback;
};

class Survey;
class RoadRuns;
struct RiverSite {
    glm::dvec2 bank,front;
    glm::dvec2 meadow() const { return bank-front*60.; }
};

struct PlanSites;
class Plan {
public:
    explicit Plan(std::uint64_t seed);
    explicit Plan(const RegionFrame& frame, std::shared_ptr<const CityPlan> cityPlan = {}, Survey* survey = nullptr);
    Plan(const RegionFrame& frame, Showcase showcase);
    Showcase showcase() const { return showcase_; }
    const CityPlan& cityPlan() const { return cityPlan_ ? *cityPlan_ : defaultCityPlan(); }

    const RegionFrame& frame() const { return frame_; }
    const grid::Bounds& bounds() const { return frame_.bounds; }
    const MetroLayout& metro() const { return metro_; }
    const Waterfronts& waterfronts() const { return waterfronts_; }
    const auto& parks() const { return parks_; }
    bool roadHasAccess(std::size_t i) const { return i < roadAccess_.size() && roadAccess_[i]; }
    const MetroPark* metroPark(glm::ivec2 borough) const;
    float parkCoverage(glm::dvec2 p) const;
    ParkAtlas parkAtlas() const;
    int villageAt(glm::ivec2 cell) const {
        const auto it = villageIndex_.find(grid::pack(cell.x, cell.y));
        return it == villageIndex_.end() ? -1 : it->second;
    }
    std::shared_ptr<const LayoutTile> layout(glm::ivec2 tile) const { return layouts_.get(*this, tile, true); }
    std::shared_ptr<const RoadNet> roadLayout(glm::ivec2 tile) const {
        const auto layout = layouts_.get(*this, tile, false);
        return layout ? std::shared_ptr<const RoadNet>(layout, &layout->streets) : nullptr;
    }
    PlotView plotsAt(grid::CellCoord cell) const;
    std::shared_ptr<const LayoutTile> countryVillage(glm::ivec2 cell) const {
        return country_.village(*this, cell);
    }
    std::optional<CountryPad> countryPad(glm::ivec2 cell) const { return country_.pad(*this,cell); }
    RoadView countryRoads(glm::dvec2 lo, glm::dvec2 hi) const {
        RoadView view;
        country_.append(*this, view, lo, hi);
        return view;
    }
    RoadView roadsNear(glm::dvec2 lo, glm::dvec2 hi) const;
    RoadView roadsNear(grid::CellCoord cell, double margin = 0.0) const {
        const glm::dvec2 at = grid::cellOrigin(cell);
        return roadsNear(at - margin, at + grid::kCellSize + margin);
    }

    const terrain::Island& island() const { return island_; }
    const std::optional<Lake>& lake() const { return island_.inlandLake(); }
    double lakeDepth(glm::dvec2 p) const { return island_.lakeDepth(p); }
    bool waterReserved(glm::dvec2 p, double bankBuffer = 0.0) const {
        return island_.reservesWater(p, bankBuffer);
    }
    std::uint64_t seed() const { return island_.seed(); }
    const std::vector<Neighbourhood>& hoods() const { return hoods_; }
    int starterTown() const { return starter_; }
    glm::dvec2 startCentre() const { return towns_.empty() ? grid::kTownCentre : towns_[starter_].centre; }
    const std::vector<Town>& towns() const { return towns_; }                        
    const std::vector<Airfield>& airfields() const { return airfields_; }
    std::vector<Airfield> showcaseAirfields(glm::dvec2 lo, glm::dvec2 hi) const;
    bool onRunway(glm::dvec2 p, double margin = 0.0) const {                                  
        for (const Airfield& a : airfields_)
            if (a.paved(p, margin)) return true;
        for (const auto& a:abandoned::sites(*this)) if (a.paved(p,margin)) return true;
        return false;
    }
                                                                               
    bool onAirfield(glm::dvec2 p, double margin = 0.0) const;
    const std::vector<Harbour>& harbours() const { return harbours_; }
    bool onHarbour(glm::dvec2 p, double margin = 0.0) const;
    const RoadNet& roads() const { return roads_; }
    const Railway& railway() const { return rail_; }
    const LocalRail& localRail() const { return localRail_; }
                                                                                         
    bool nearRail(glm::dvec2 p, double margin) const { return rail_.distance(p, kRailHalf + margin) < kRailHalf + margin || localRail_.near(p,4.+margin); }
    const std::vector<RoadStop>& stops() const { return stops_; }
    const std::vector<Plot>& plots() const { return plots_; }
    const auto& outposts() const { return outposts_; }
    const auto& showrooms() const { return showrooms_; }
    const ShowroomSite* showroomIn(grid::CellCoord cell) const {
        const auto it=showroomIndex_.find(grid::key(cell));
        return it==showroomIndex_.end() ? nullptr : &showrooms_[it->second];
    }
    const auto& precincts() const { return precincts_; }
    const auto& studios() const { return studios_; }
    const Station* studioAt(grid::CellCoord cell) const {
        for (const auto& s : studios_)
            if (grid::cellAt(s.centre.x,s.centre.y) == cell) return &s;
        return nullptr;
    }
    const std::optional<Station>& station() const { return station_; }                     
    const std::vector<Track>& tracks() const { return tracks_; }
    double trackDistance(glm::dvec2 point,double within=50.) const;
    using TrackView=std::vector<std::reference_wrapper<const Track>>;
    TrackView tracksIn(glm::dvec2 lo,glm::dvec2 hi) const;
                                                                                              
    bool farmstead(const Farm& f) const;
                                                          
    const std::vector<std::uint32_t>& plotsIn(grid::CellCoord c) const;
    Region region(glm::dvec2 p) const { return regionAt(island_, hoods_, p); }
                                                                                    
    grid::Zone zoneAt(glm::dvec2 p) const;
                                                                                         
                               
    const auto& riverSites() const { return riverSites_; }
    const RiverSite* riverSite(glm::ivec2 cell) const {
        const auto it=riverByTile_.find(grid::pack(cell.x,cell.y));
        return it==riverByTile_.end() ? nullptr : &riverSites_[it->second];
    }
    bool farmland(glm::dvec2 p, bool steep = true) const {
        if (waterReserved(p, 14.0)) return false;
        if (const auto* site=riverSite(layoutAt(p)); site && glm::distance(p,site->meadow())<165.) return false;
        const Region r = steep ? region(p) : hoodAt(island_, hoods_, p);
        return r.hood < 0 && metro_.district(p) == District::Rural && !r.green && land(p).cultivation > 0.5 && !onAirfield(p, 20.0) && !onHarbour(p, 20.0) && !nearRail(p, 15.0);
    }
    Land land(glm::dvec2 p) const;
    Farm farmAt(glm::dvec2 p) const { return town::farmAt(island_, p); }

private:
    friend struct gen::greenway::Bed;
    friend class MapPasses;
    enum class Scope { Passes, Complete };
    Plan(const RegionFrame&,std::shared_ptr<const CityPlan>,Survey*,Scope);
    friend std::span<const abandoned::Field> abandoned::sites(const Plan&);
    void buildProvinces(Survey* survey);
    void buildReference(const RegionFrame& frame,Survey* survey);
    std::shared_ptr<const CityPlan> cityPlan_;
    Showcase showcase_ = Showcase::None;
    RegionFrame frame_;
    terrain::Island island_;
    std::vector<Neighbourhood> hoods_;
    std::vector<Town> towns_;
    int starter_=0;
    std::vector<Airfield> airfields_;                                             
    MetroLayout metro_;
    std::vector<MetroPark> parks_;
    Waterfronts waterfronts_;
    std::unordered_map<std::uint64_t, std::size_t> parksByBorough_;
    void planMetroParks();
    LayoutCache layouts_;
    CountryRoads country_;
    std::vector<Harbour> harbours_;
    RoadNet roads_;
    std::vector<bool> roadAccess_;
    Railway rail_;
    LocalRail localRail_;
    std::vector<RoadStop> stops_;
    std::vector<Plot> plots_;
    std::vector<Track> tracks_;
    std::optional<Station> station_;
    std::vector<Outpost> outposts_;
    std::vector<Station> studios_;
    std::vector<ShowroomSite> showrooms_;
    std::unordered_map<std::uint64_t,std::size_t> showroomIndex_;
    void planShowrooms();
    void planPrecincts();
    std::vector<Precinct> precincts_;
    void planRiverSites();
    std::vector<RiverSite> riverSites_;
    std::unordered_map<std::uint64_t,std::size_t> riverByTile_;
    std::unordered_map<std::uint64_t, int> villageIndex_;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> plotIndex_;
    std::unordered_set<std::uint64_t> farmsteads_;
    std::shared_ptr<const RoadRuns> runs_;
    std::shared_ptr<PlanSites> sites_;
};

                                                                                          
                                                                            
std::vector<std::uint8_t> debugMap(const Plan& plan, int size, double half = 0.0);

}                   
