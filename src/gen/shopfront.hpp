                                                                                                 
                                                                                       
                                                                                              
                                                                  
#pragma once

#include "gen/facade.hpp"
#include "mesh.hpp"

#include <cstdint>

namespace gen {

inline constexpr int kShopNames = 16;                                    
// The sign and its window displays use the same seeded run of bays.
struct Shop {
    int bays;
    glm::vec3 board, canvas;
    std::uint32_t name;
};
inline Rng shopRng(std::uint64_t seed) { return Rng(rng::hash(seed, 0x5809)); }
Shop nextShop(Rng& random, int total, int remaining, bool spanish);

void shopfront(MeshBuilder& m, const Wall& w, const FacadeSpec& f, std::uint64_t seed, int lod);

}                  
