                                                                                                 
                                                                                       
                                                                                              
                                                                  
#pragma once

#include "gen/facade.hpp"
#include "mesh.hpp"

#include <cstdint>

namespace gen {

inline constexpr int kShopNames = 16;                                    
void shopfront(MeshBuilder& m, const Wall& w, const FacadeSpec& f, std::uint64_t seed, int lod);

}                  
