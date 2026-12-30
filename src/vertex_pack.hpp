                                                                                              
                                                                                                
                                                                                            
                                                                                              
                                                                                        
#pragma once

#include "scene.hpp"
#include "gen/armoury_site.hpp"
#include "street_block.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

struct PackedVertex {
    glm::vec3 pos;
    glm::vec2 uv;
    std::uint32_t normalMaterial;                                                    
    std::uint32_t color;                                                             
    std::uint32_t windowId;
};
static_assert(sizeof(PackedVertex) == 32);

namespace pack {

                                                                                       
                                                      
std::uint32_t smallFloat(float v, int mantissa);
float unSmallFloat(std::uint32_t bits, int mantissa);
std::uint32_t octNormal(glm::vec3 n);                                      
glm::vec3 unOctNormal(std::uint32_t bits);

PackedVertex vertex(const Vertex& v);
Vertex unpack(const PackedVertex& p);              
std::vector<PackedVertex> vertices(const std::vector<Vertex>& v);

                                                                                      
struct Mesh {
    std::vector<PackedVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::size_t opaqueIndices = 0;                                                   
    std::size_t translucentOffset = 0;
    std::vector<cull::Building> buildings{}; // CPU only, not part of the GPU upload.
    std::vector<gen::armoury::Site> counters{}; // Origins of the displays on the basement walls.
    std::vector<glm::vec4> lamps{}; // Local light position and reach multiplier, CPU only.
    std::size_t groundIndices = 0, surfaceIndices = 0;
    bool empty() const { return indices.empty(); }
    std::size_t bytes() const {
        return vertices.size() * sizeof(PackedVertex) + indices.size() * sizeof(std::uint32_t);
    }
};
                                                                          
Mesh indexed(const std::vector<Vertex>& triangles);

Mesh indexedCell(const std::vector<Vertex>& triangles, std::vector<cull::Building> buildings = {});

}                   
