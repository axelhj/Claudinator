                                                              
                                                                                           
                                                                                                
                                                                                           
                                                                                              
                                                                                               
                                                                                             
                                                                                           
                                                                                             
                                                                                            
                                                                                              
                                                                                           
                                                                                    
                                                              
#pragma once

#include "terrain_cut.hpp"
#include "terrain_desert.hpp"
#include "terrain_massif.hpp"
#include "terrain_relief.hpp"
#include "terrain_islets.hpp"

#include <memory>
#include "watershed.hpp"
#include "grid.hpp"
#include "lakes.hpp"
#include "small_lakes.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <vector>

namespace terrain {

struct Quarry;
class Quarries;
class CityContours;

enum class Landscape : std::uint8_t { Plain, Hills, Mountains };
inline constexpr int kLandscapes = 3;

inline constexpr double kIslandRadius = 3500.0;                                                
inline constexpr double kMainlandRadius = 30000.0;
inline constexpr double kMainlandOverlap = 1200.0;                                                    
inline constexpr double kSitePitch = 6000.0;                                   
inline constexpr double kFarIslandRadius = 9000.0;                      
inline constexpr double kStrait = 2200.0;                                                           
inline constexpr double kBeachInland = 600.0;                                   
                                                                                                 
inline constexpr double kPlainHills = 38.0, kPlainHillsFrom = 2500.0;
                                                                                        
inline constexpr double kCoastalClearance = 0.8, kWetFringe = 0.30;
inline constexpr double kSeaDepth = 80.0;                                       
                                                                                             
                                               
inline constexpr double kPadRadius = 70.0, kPadBlend = 40.0;

                                                                                                 
                                                        
struct Pad {
    glm::dvec2 centre{0.0}, axis{1.0, 0.0};                             
    glm::dvec2 half{0.0};
    double height = 0.0, blend = 80.0;
};

struct Sample {
    double height = 0.0;                                  
    double shore = 0.0;                                                   
    std::array<double, kLandscapes> weight{};             
};

class Island {
public:
    explicit Island(std::uint64_t seed, grid::Bounds bounds = {}, double mainlandRadius = kMainlandRadius, bool variedPlains = true);

    void setPlanet() { planetary_=true; }
    void setRegional() { planetary_=connectedWorld_=regional_=true; }
    bool regional() const { return regional_; }
    bool planetary() const { return planetary_; }
    void setDesert() { desert_=true; }
    bool desert() const { return desert_; }
    void setJungle() { jungle_=true; }
    bool jungle() const { return jungle_; }
    const IsletGroup& islets() const { return islets_; }
    void setIslets(IsletGroup islets) { islets_=std::move(islets); }
    Sample sample(glm::dvec2 xz) const {
        auto base=sampleBase(xz);
        if (islets_.near(xz)) islets_.shape(xz,base);
        if (desert_ && base.height>0.)
            base.height+=desert::relief(seed_,xz,base.shore,base.height,reliefMask_.weight(xz));
        return base;
    }
    double height(glm::dvec2 xz) const { return sample(xz).height; }
    glm::vec3 desertTint(glm::dvec2 p) const {
        const auto* lake=ponds().at(p,42.);
        const auto damp=lake ? 1.-glm::smoothstep(3.,42.,lake->bank(p)) : 0.;
        return {1.f,float(damp),0.f};
    }
    double shore(glm::dvec2 xz) const;
    double homeShore(glm::dvec2 xz) const;                            
    double mainShore(glm::dvec2 xz) const;                       
    double farShore(glm::dvec2 xz) const;                             
                                                                                                        
    double ground(glm::dvec2 xz) const;
    double groundBeforeRoadCuts(glm::dvec2 xz) const { return sampleGround(xz,false); }
    void setCityContours(std::shared_ptr<const CityContours> hills) { hills_ = std::move(hills); }
    void setQuarries(std::shared_ptr<const Quarries> sites) { quarries_ = std::move(sites); }
    const Quarries* quarries() const { return quarries_.get(); }
    const Quarry* quarryNear(grid::CellCoord cell) const;
    bool quarryReserved(glm::dvec2 p, double margin = 0.) const;
    using GroundProfile = double (*)(std::uint64_t, glm::dvec2);
    void setGroundProfile(GroundProfile profile) { groundProfile_ = profile; }
    void extendMainland() { connectedWorld_ = true; }
    void level(const Pad& pad) {
        const double reach = pad.half.x + pad.half.y + pad.blend;
        const auto lo = padCell(pad.centre - reach), hi = padCell(pad.centre + reach);
        for (int z=lo.y; z<=hi.y; ++z) for (int x=lo.x; x<=hi.x; ++x)
            pads_[grid::pack(x,z)].push_back(pad);
    }
    bool nearCut(grid::CellCoord cell) const { return cut_.index.contains(grid::key(cell)); }
    void carve(Cut cut) { cut_ = std::move(cut); }                                                   
    void setRoadCuts(Cut cut) { roadCuts_ = std::make_shared<const Cut>(std::move(cut)); }
    void setReliefMask(ReliefMask mask) { reliefMask_ = std::move(mask); }
    double reliefWeight(glm::dvec2 p) const { return reliefMask_.weight(p); }
    const Massif& massif() const { return massif_; }
    void placeMassif();
    const Watershed& watershed() const { return watershed_; }
    bool nearRiver(glm::dvec2 p, double buffer = 0.0) const {
        const auto water = watershed_.sample(p);
        return water && water->signedBankDistance < buffer;
    }
    void setWatershed(Watershed water) { watershed_ = std::move(water); }
    const std::optional<town::Lake>& inlandLake() const { return lake_; }
    void setLake(std::optional<town::Lake> lake) { lake_ = std::move(lake); }
    const Ponds& ponds() const {
        static const Ponds none;
        return ponds_ ? *ponds_ : none;
    }
    void setPonds(std::vector<Pond> ponds) { ponds_=std::make_shared<const Ponds>(std::move(ponds)); }
    void setSmallLakes(std::shared_ptr<const SmallLakes> field) {
        const auto all=ponds().all();
        ponds_=std::make_shared<const Ponds>(std::vector<Pond>(all.begin(),all.end()),std::move(field));
    }
    std::optional<Pond> smallLake(glm::dvec2 p,double margin=0.) const {
        return ponds_ && ponds_->field() ? ponds_->field()->at(*this,p,margin) : std::nullopt;
    }
    double lakeDepth(glm::dvec2 p) const {
        if (const auto lake=smallLake(p)) return lake->depthAt(lake->bank(p));
        if (ponds_) if (const auto* lake=ponds_->at(p)) return lake->depthAt(lake->bank(p));
        return lake_ ? lake_->depth(p) : 0.0;
    }
    std::optional<double> inlandWaterLevel(glm::dvec2 p) const {
        if (lake_ && lake_->depth(p) > 0.0) return lake_->surface;
        if (ponds_) if (const auto* lake=ponds_->at(p)) return lake->surface;
        if (const auto pool=smallLake(p)) return pool->surface;
        const auto water = watershed_.sample(p);
        if (water && water->signedBankDistance < 0.0) return water->surface;
        return std::nullopt;
    }
    bool reservesWater(glm::dvec2 p, double riverBuffer = 0.0) const {
        return nearRiver(p, riverBuffer) || (lake_ && lake_->depth(p) > 0.0)
            || (ponds_ && ponds_->at(p, riverBuffer)) || smallLake(p,riverBuffer).has_value();
    }
    double plazaHeight() const { return plaza_; }

    std::uint64_t seed() const { return seed_; }
    glm::dvec2 centre() const { return centre_; }
    glm::dvec2 beachDir() const { return beachDir_; }                             
    glm::dvec2 ridgeA() const { return sites_[3].a; }
    glm::dvec2 ridgeB() const { return sites_[3].b; }
    double mainlandRadius() const { return mainlandRadius_; }
    glm::dvec2 mainCentre() const { return mainCentre_; }
    glm::dvec2 farCentre() const { return farCentre_; }
                                                                                                
    glm::dvec2 straitMain() const { return straitMain_; }
    glm::dvec2 straitFar() const { return straitFar_; }

private:
    struct Site {
        glm::dvec2 pos{0.0};
        Landscape type = Landscape::Plain;
        glm::dvec2 a{0.0}, b{0.0};                                    
        double width = 1100.0;                                   
        double scale = 1.0;                              
    };
    struct Weighted {
        std::array<const Site*, 9> site{};
        std::array<double, 9> w{};
        int n = 0;
    };
                                                                                              
                                                 
    struct Shared {
        glm::dvec2 xz{0.0};
        double relief = -1.0;
        bool warped = false;
        glm::dvec2 warp{0.0};
        double plain = std::numeric_limits<double>::quiet_NaN(), hills = std::numeric_limits<double>::quiet_NaN();
    };
    glm::dvec2 warp(Shared& s) const;
                                                                          
    Weighted homeWeights(Shared& s) const;
    Weighted mainWeights(Shared& s) const;
    void placeFarIsland(glm::dvec2 half);
    double landHeight(const Site& site, Shared& s) const;
                                                                    
    Sample part(const Weighted& w, double shore, Shared& s, double minWidth, bool coastalFoothills) const;

    Sample sampleBase(glm::dvec2 xz) const;
    IsletGroup islets_;
    double outerShore(glm::dvec2 at) const;
    std::uint64_t seed_;
    GroundProfile groundProfile_ = nullptr;
    bool desert_=false, planetary_=false, jungle_=false;
    bool connectedWorld_ = false, variedPlains_, regional_=false;
    double mainlandRadius_;
    glm::dvec2 centre_{0.0}, beachDir_{1.0, 0.0};
    std::array<Site, 4> sites_{};                                         
    glm::dvec2 mainCentre_{0.0}, farCentre_{0.0}, straitMain_{0.0}, straitFar_{0.0};
    glm::ivec2 siteLo_{0};                                                          
    int siteN_ = 0;
    std::vector<Site> mainSites_;
    double plaza_ = 0.0;


    static glm::ivec2 padCell(glm::dvec2 p) { return glm::ivec2(glm::floor(p/4096.)); }
    std::unordered_map<std::uint64_t, std::vector<Pad>> pads_;
    const std::vector<Pad>& padsAt(glm::dvec2 p) const {
        static const std::vector<Pad> none;
        if (pads_.empty()) return none;
        const auto cell = padCell(p);
        const auto found = pads_.find(grid::pack(cell.x, cell.y));
        return found == pads_.end() ? none : found->second;
    }
    Massif massif_;
    Watershed watershed_;
    std::optional<town::Lake> lake_;
    std::shared_ptr<const Ponds> ponds_;
    std::shared_ptr<const Quarries> quarries_;
    std::shared_ptr<const CityContours> hills_;
    ReliefMask reliefMask_;
    friend class SmallLakes;
    double sampleGround(glm::dvec2 xz, bool roadCuts) const;
    Cut cut_;
    std::shared_ptr<const Cut> roadCuts_;
};

                                                                                           
                                                                                              
                                                                               
std::vector<std::uint8_t> debugMap(const Island& island, int size, bool centre = true, double half = 0.0,
                                   glm::dvec2 origin = glm::dvec2(0));                                 

}                      
