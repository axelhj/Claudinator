                                                                                              
                                                                                              
                                                                                               
                                                                                 
#pragma once

#include "scene.hpp"
#include "gen/tree_look.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace gen {

enum class Model : std::uint8_t {
                           
    BroadleafA, BroadleafB, BroadleafC,
    LiveOakA, LiveOakB,
    PalmA, PalmB, PalmC,
    PineA, PineB, PineC, GrandHardwood, GrandPine,
                                                        
    BushA, BushB, BushC,
    AzaleaA, AzaleaB,
    PalmettoA, PalmettoB,
                                                               
    GrassA, GrassB, Reeds,
                                                                                                          
    CropStalks, CropHead,
                                                                                                  
    Sedan, Coupe, Suv, Van, BoxVan, Hatchback, Estate, Pickup, Executive, Taxi, HatchUpright, CoupeShort, Saetta,
                                                                                                
    Bench, Mailbox, Hydrant, Bin, Cabinet, Pallet, Barrels, Bales, Trough, Timber, Planter, Transit, Lantern, Chevron, Semi, FreightTrailer,
    CafeBike, CruiserBike,
    Count
};
inline constexpr int kModelCount = int(Model::Count);
inline constexpr int kFirstBush = int(Model::BushA);
inline constexpr int kPlantLods = 3;                                                             
inline constexpr double kPlantChunk = 64.0;                                                   
                                                                                    
inline constexpr float kPlantNear = 120.0f;                         
inline constexpr float kTreeNear = 95.0f, kTreeFar = 535.0f;
inline constexpr float kTreeCanopyStart = 3250.0f, kTreeCanopyEnd = 4200.0f;
                                                                                   
inline constexpr float kShadowNear = 40.0f;
                                                                                   
inline constexpr float kPlantFade = 10.0f, kShadowFade = 4.0f;

                                                                                 
                                                                                             
                                                                            
std::vector<Vertex> plantMesh(Model m, int lod, TreeLook look = {}, std::vector<Vertex>* close = nullptr);
inline bool shrub(Model m) { return m >= Model::BushA && m <= Model::PalmettoB; }
inline bool smallProp(Model m) { return m >= Model::Mailbox; }
inline bool pine(Model m) { return (m>=Model::PineA && m<=Model::PineC) || m==Model::GrandPine; }
inline bool hasImpostor(Model m) { return int(m) < kFirstBush; }
                                                                                            
                                                                                     
                                                 
struct ImpostorFrame {
    float radius = 1.0f, bottom = 0.0f, top = 1.0f;
};
ImpostorFrame impostorFrame(const std::vector<Vertex>& lod0);
                                                                                              
        
float crownRadius(Model m);
inline constexpr float kImpostorTopAt = 0.62f;
                                                                                           
                                                                                       
inline bool isCutout(const Vertex& v) {
    return (v.material == std::uint32_t(Material::Leaves) && (v.windowId & 15u) != 0u) ||
           v.material == std::uint32_t(Material::Impostor);
}
                                                                       
bool castsShadow(Model m);
inline constexpr float kGrassFar = 49.0f;
inline bool isGrass(Model m) { return m >= Model::GrassA && m <= Model::CropHead; }              

                                                             
struct Plant {
    Model model = Model::BroadleafA;
    glm::vec3 pos{0.0f};                                 
    float yaw = 0.0f;                        
    float scale = 1.0f;
    glm::vec3 tint{1.0f};
    float pitch = 0.0f;
};

                                                          
struct Instance {
    glm::vec3 pos;
    float yaw;
    glm::vec3 tint;
    float scale;
};
static_assert(sizeof(Instance) == 32);

                                                                                           
struct InstanceGroup {
    Model model = Model::BroadleafA;
    std::uint32_t first = 0, count = 0;
    glm::vec3 lo{0.0f}, hi{0.0f};                                               
    float maxScale = 0.0f;
};

struct Instances {
    std::vector<Instance> data;
    std::vector<InstanceGroup> groups;
    bool empty() const { return data.empty(); }
    std::size_t bytes() const { return data.size() * sizeof(Instance); }
};

                                                                                 
Instances packPlants(std::vector<Plant> plants);

}                  
