                                                                                         
                                                                                            
                                                                                             
                                                                                         
                                                                                         
                                                                                              
                                                                                      
#pragma once

#include "bushes.hpp"
#include "cull.hpp"
#include "gen/plants.hpp"
#include "gl.hpp"
#include "grid.hpp"
#include "vertex_pack.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

                                                                       
void setPackedVertexFormat(GLuint vao);

inline constexpr double kLodFadeSeconds = 0.6;                                           

class Instancing {
public:
    void setTreeDetail(float near, float far) { treeNear_ = near; treeFar_ = far; }
    void init();                                        
                                                                                            
                                                                                           
                                 
    void uploadCell(grid::CellCoord cell, int lod, const gen::Instances& instances, double now,
                    bool fade);
    void evictCell(grid::CellCoord cell, double now);
                                                                                           
    bool updateFades(double now);
                                                                             
                                                                                             
                                                        
    void setHiddenCars(const std::vector<glm::dvec3>& slots);
                                                                       
    static constexpr std::size_t kBends = 8;
    void setBends(const std::vector<phys::BushBend>& bends) { bends_ = bends; }

    struct Counts {
        long long instances = 0, triangles = 0;
    };
                                                                                             
                                                                                           
                                                                                           
    enum class Only { All, Solid, Cutout, Glass };
                                                                                            
                                                                                        
                                                                                       
                        
    Counts draw(const gl::Program& program, const glm::mat4& viewProj, glm::dvec3 renderOrigin,
                glm::vec3 eye, bool shadowPass, double now, Only only = Only::All, int phase = -1) const;
    std::size_t cells() const { return cells_.size(); }
                                                                                  
    void drawModel(gen::Model m, int lod, const gl::Program& program) const;

private:
    float treeNear_ = gen::kTreeNear, treeFar_ = gen::kTreeFar;
    std::vector<glm::dvec3> hidden_;
    std::vector<phys::BushBend> bends_;
    struct Set {
        gl::Buffer buffer;
        cull::Aabb bounds;
        gen::Instances instances;                                          
        glm::dvec3 origin{0.0};
        int lod = 0;
        float initialOpacity = 1.0f;
        double fadeStart = -1.0;                                                          
        std::vector<std::pair<std::uint32_t, gen::Instance>> cars;                                 
    };
    void applyHidden(Set& s) const;
    struct Locations {
        GLint offset, fadeMode, fade, fadeRange, visibility, midTree, cellOpacity, transitionSide;
    };
    struct ModelMesh {
        gl::Buffer buffer;                                                
        GLsizei count = 0;            
        std::size_t indexOffset = 0;
        cull::Aabb bounds;
    };
    static void upload(ModelMesh& mm, const std::vector<Vertex>& vertices);
    Set makeSet(const gen::Instances& instances, glm::dvec3 origin, int lod);
                                                                                             
    void drawSet(const Set& s, const cull::Frustum& f, glm::dvec3 renderOrigin, glm::vec3 eye,
                 bool shadowPass, const Locations& loc, int fadeMode, float weight, Only only, int phase,
                 Counts& counts) const;

                                                     
    static constexpr int kParts = 3;
    std::array<std::array<std::array<ModelMesh, kParts>, gen::kPlantLods>, gen::kModelCount> models_;
    std::unordered_map<std::uint64_t, Set> cells_;
    std::unordered_map<std::uint64_t, Set> leaving_;                        
    gl::VertexArray vao_;                                                                 
    gl::Buffer unitInstance_;                                           
};
