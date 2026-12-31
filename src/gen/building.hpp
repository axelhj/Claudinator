                                                                                          
                                                                                         
                                                                                            
                                                   
#pragma once

#include "gen/facade.hpp"
#include "mesh.hpp"
#include "parcel.hpp"
#include "rng.hpp"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace gen {

enum class BuildingType : std::uint8_t { Office, HighRise, Victorian, Barn, Warehouse, Shed, Civic, Loft, Villa, Flex, RowHouse, Count };
inline constexpr int kBuildingTypes = static_cast<int>(BuildingType::Count);
const char* buildingTypeName(BuildingType t);

struct Footprint {
    glm::vec2 min{0.0f}, max{0.0f};
    glm::vec2 size() const { return max - min; }
    glm::vec2 centre() const { return (min + max) * 0.5f; }
    Footprint inset(float d) const { return {min + d, max - d}; }
};

                                                                                           
                                                                                           
                                                                                       
                                                                                              
enum class RowHouse : std::uint8_t { None, Owned, Rented };
struct RowDetails {
    std::uint8_t style=0, floors=0, number=0;
};
enum class StoneHouse : std::uint8_t { None, Limestone, Brownstone };
enum class Facility : std::uint8_t { None, Barracks, Newsroom, PoliceOffice, Headquarters };
constexpr bool policeFacility(Facility f) { return f==Facility::PoliceOffice || f==Facility::Headquarters; }
enum class Carport : std::uint8_t { None, Street, Underground };
enum class OfficeStyle : std::uint8_t { Curtain, Ribbon, Punched, Loft };
struct OfficeParams {
    Facility facility = Facility::None;
    Footprint box;                             
    int front = 0;
    OfficeStyle style = OfficeStyle::Ribbon;
    FacadeSpec facade;
    float parapet = 1.0f;                          
    int hvac = 2;                          
    bool canopy = true;
    bool waterTank = false;         
    bool apartments = false;
    bool shops = false;                                                                                 
    std::uint64_t seed = 0;
    RowHouse rowHouse=RowHouse::None;
    RowDetails row{};
    StoneHouse stone = StoneHouse::None;
    std::uint8_t partyWalls = 0; // One bit per face in footprintWalls order.
    bool historic = false; // Original town houses, separate from taller residential terraces.
    town::Outline outline{};
};
OfficeParams randomOffice(Rng& r, Footprint lot, int front, std::uint64_t seed);
OfficeParams randomLoft(Rng& r, Footprint lot, int front, std::uint64_t seed);
                                                                                
void styleOffice(Rng& r, OfficeParams& p);
void generateOffice(MeshBuilder& m, const OfficeParams& p, int lod);

                                                                                              
                                                                                              
enum class Crown : std::uint8_t { Flat, Spire, Pyramid, Stepped, Mast };
struct HighRiseParams {
    Footprint box;                                     
    int front = 0;
    bool podium = true;
    FacadeSpec podiumFacade;
    float towerInset = 3.0f;                                 
    int floors = 30;                                           
    int tiers = 2;                       
    float setback = 2.0f;                      
    FacadeSpec tower;                                          
    Crown crown = Crown::Flat;
    float crownHeight = 12.0f;
    std::uint64_t seed = 0;
};
HighRiseParams randomHighRise(Rng& r, Footprint lot, int front, std::uint64_t seed);
struct HighRiseSection {
    Footprint box;
    FacadeSpec facade;
    float base;
};
std::vector<HighRiseSection> highRiseSections(const HighRiseParams& p);
void generateHighRise(MeshBuilder& m, const HighRiseParams& p, int lod);

                                                                                                               
                                                                                         
                                                                                            
enum class VictorianRoof : std::uint8_t { SideGable, FrontGable, Hip };
struct VictorianParams {
    Footprint box;
    int front = 0;
    FacadeSpec facade;                                                                
    VictorianRoof roof = VictorianRoof::FrontGable;
    float pitch = 1.0f;                     
    Surface roofSurface{Material::Shingles};
    int dormers = 0;                                             
    bool turret = false;
    int turretCorner = 0;                                    
    bool porch = true;
    float porchDepth = 2.2f;
    std::uint64_t seed = 0;
};
VictorianParams randomVictorian(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateVictorian(MeshBuilder& m, const VictorianParams& p, int lod);
                                                                       
struct LocalBox {
    glm::vec3 min{0.0f}, max{0.0f};
};
                                                                                            
                                                                     
std::vector<LocalBox> porchBoxes(const VictorianParams& p);
                                                                                           
Footprint victorianFootprint(const VictorianParams& p);

                                                                                              
                                                                                             
struct BarnParams {
    Footprint box;
    int front = 0;
    float eave = 5.0f;                  
    bool gambrel = true;                       
    float pitch = 1.0f;                             
    Surface wall{Material::Clapboard, {0.62f, 0.2f, 0.16f}}, trim{Material::TrimPaint};
    Surface roof{Material::StandingSeam, {0.45f, 0.62f, 0.52f}};
    int sideWindows = 3;                  
    bool cupola = false;
    std::uint64_t seed = 0;
};
BarnParams randomBarn(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateBarn(MeshBuilder& m, const BarnParams& p, int lod);

                                                                                           
                                                                                              
                                                                                          
struct WarehouseParams {
    Footprint hall, annex;                                                       
    int front = 0;
    float height = 8.0f;                     
    int docks = 3;
    Surface cladding{Material::CorrugatedSteel};
    FacadeSpec annexFacade;
    bool skylights = true;
    std::uint64_t seed = 0;
};
WarehouseParams randomWarehouse(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateWarehouse(MeshBuilder& m, const WarehouseParams& p, int lod);

                                                                                                
struct ShedParams {
    Footprint box;
    int front = 0;
    float eave = 2.2f, rise = 0.8f;                                 
    bool garage = false;                                   
    bool carport = false;                                                       
    Surface wall{Material::Clapboard}, roof{Material::Shingles};
    std::uint64_t seed = 0;
};
ShedParams randomShed(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateShed(MeshBuilder& m, const ShedParams& p, int lod);
struct LocalBox;
std::vector<LocalBox> carportBoxes(const ShedParams& p);                         

                                                                                          
                                                                                              
struct CivicParams {
    Footprint box;                                                           
    int front = 0;
    FacadeSpec facade;
    int columns = 4;           
    float spacing = 2.9f, porticoDepth = 3.6f, plinth = 1.2f;
    Surface stone{Material::Concrete}, trim{Material::TrimPaint}, roof{Material::StandingSeam};
    Surface dome{Material::StandingSeam};
    bool cupola = true, clock = true;
    glm::vec3 flag{0.1f, 0.2f, 0.6f};
    int poleSide = 1;                                                                           
    std::uint64_t seed = 0;
};
CivicParams randomCivic(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateCivic(MeshBuilder& m, const CivicParams& p, int lod);
                                                 
Footprint civicFootprint(const CivicParams& p);
                                                                                        
                                               
std::vector<LocalBox> civicBoxes(const CivicParams& p);

                                                                                             
                                                                                             
                                                                                          
struct VillaParams {
    Footprint box;                                            
    int front = 0;
    FacadeSpec facade;
    bool grand = false;
    bool hip = true;
    float pitch = 0.4f;                     
    Surface roof{Material::Shingles};
    float garageWidth = 0.0f, garageDepth = 6.5f, garageSet = 0.8f;                   
    int garageSide = 1;                                                        
    bool chimney = false;
    std::uint64_t seed = 0;
    bool cottage = false, desert = false;
    Footprint courtyard;
    bool fortified() const { return courtyard.max.x > courtyard.min.x; }
};
VillaParams randomVilla(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateVilla(MeshBuilder& m, const VillaParams& p, int lod);
Footprint villaFootprint(const VillaParams& p);                     
std::vector<LocalBox> villaBoxes(const VillaParams& p);                                  

                                                                                       
                                                                                           
struct FlexParams {
    Footprint box;                    
    int front = 0;
    FacadeSpec office;
    float officeDepth = 8.0f, hallHeight = 8.0f;
    Surface cladding{Material::CorrugatedSteel};
    int doors = 1;                                             
    int doorSide = 1;                                           
    std::uint64_t seed = 0;
};
FlexParams randomFlex(Rng& r, Footprint lot, int front, std::uint64_t seed);
void generateFlex(MeshBuilder& m, const FlexParams& p, int lod);

                                                                                                
struct BuildingParams {
    BuildingType type = BuildingType::Office;
    OfficeParams office;
    HighRiseParams highRise;
    VictorianParams victorian;
    BarnParams barn;
    WarehouseParams warehouse;
    ShedParams shed;
    CivicParams civic;                       
    VillaParams villa;
    FlexParams flex;
};
BuildingParams randomBuilding(BuildingType type, std::uint64_t seed, Footprint lot, int front, bool mediterranean=false,bool avenue=false);
void generateBuilding(MeshBuilder& m, const BuildingParams& p, int lod);
                                                                   
Footprint footprintOf(const BuildingParams& p);
                                                              
void generateBuilding(MeshBuilder& m, BuildingType type, std::uint64_t seed, Footprint lot,
                      int front, int lod);

                                                                                           
                                                                                              
                                                                                            
                      
glm::vec3 turnFront(glm::vec3 v, int front);
void placeFrom(MeshBuilder& m, std::size_t first, glm::vec2 centre, int front);
                                                                                               
                                         
Footprint frontBox(Footprint lot, int front, float width, float depth, float setback);
                                                                                              
void facadeAround(MeshBuilder& m, const Footprint& f, const FacadeSpec& s, int front, int lod,
                  float y = 0.0f);
                                                                                              
                                                                                              
                             
struct Opening {
    Rect cell;
    WindowSpec spec;
    std::uint32_t id = 0;
};
void wallWithOpenings(MeshBuilder& m, const Wall& w, float height,
                      const std::vector<Opening>& openings, const Surface& wall, int lod);
                                                                                           
void flatRoof(MeshBuilder& m, const Footprint& f, float y, float parapet, const Surface& wall,
              int lod, const Footprint* opening = nullptr);
                                                              
void hvacUnit(MeshBuilder& m, glm::vec2 centre, glm::vec2 half, float y, int lod);

}                  
