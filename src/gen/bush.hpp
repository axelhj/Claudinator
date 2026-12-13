                                                                                             
                                                                               
#pragma once

#include "scene.hpp"

#include <cstdint>
#include <vector>

namespace gen {

                                                                                      
std::vector<Vertex> roundBush(std::uint64_t seed, int lod);
                                                                                  
std::vector<Vertex> azalea(std::uint64_t seed, int lod);
                                                                                
std::vector<Vertex> palmetto(std::uint64_t seed, int lod);
                                                                                       
std::vector<Vertex> grassTuft(std::uint64_t seed, int lod);
std::vector<Vertex> reedClump(std::uint64_t seed, int lod);
                                                                                               
                                                                                
std::vector<Vertex> cropStalks(std::uint64_t seed, int lod);
std::vector<Vertex> cropHead(std::uint64_t seed, int lod);

}                  
