                                                                                                 
                                                                                            
                                                                                        
#pragma once

#include <cstdint>

enum class Material : std::uint32_t {
    Ground,                                                         
    Asphalt,
    Concrete,
    Brick,
    Clapboard,                                             
    TrimPaint,                                             
    Shingles,
    CorrugatedSteel,
    StandingSeam,                                                  
    Aluminum,
    Glass,
    Sand,                                                                      
    Rock,
    Fence,                                                                                     
    Hedge,
    Crop,                                                                            
    Leaves,                                                                                     
    Bark,                                               
    Impostor,                                                                            
    CarPaint,                                                                                  
    Rubber,                     
    Skin,                                                                  
    Cloth,                                              
    Denim,                                          
    Plaid,                                                            
    Paving,                                                                                           
    Kerb,                                                       
    Sign,                                                                                            
    Lamp,                                                                  
    CarGlass,                                                                                    
    DirtTrack,                                                      
    FloorBoards,                                       
    FloorTile,                           
    LakeWater,                                                                         
    ForestFloor,
    Count
};

constexpr int kMaterialCount = static_cast<int>(Material::Count);
constexpr float kMaterialTile = 2.0f;                                                            
