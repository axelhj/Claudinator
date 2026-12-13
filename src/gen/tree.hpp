                                                                                             
                                                                                          
                                                                                         
                                                                                                            
                                                                                              
                                                                                       
                                                                
#pragma once

#include "scene.hpp"

#include <cstdint>
#include <vector>

namespace gen {

                                        
std::vector<Vertex> broadleafTree(std::uint64_t seed, int lod);
                                                                                            
                                                                                               
std::vector<Vertex> liveOak(std::uint64_t seed, int lod);
                                                                                        
std::vector<Vertex> palmTree(std::uint64_t seed, int lod);
                                                                                 
std::vector<Vertex> pineTree(std::uint64_t seed, int lod);

}                  
