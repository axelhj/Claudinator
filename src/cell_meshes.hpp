                                                                                              
                                                                                             
                                                                                                 
                                                                                               
                                                                             
#pragma once

#include "cull.hpp"
#include "ground_surface.hpp"
#include "gen/plants.hpp"
#include "gl.hpp"
#include "grid.hpp"
#include "instancing.hpp"
#include "vertex_pack.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

struct GpuMesh {
    gl::Buffer buffer;                                                
    GLsizei opaqueCount = 0;
    GLsizei count = 0;            
    std::size_t indexOffset = 0;
    glm::dvec3 origin{0.0};                                              
    cull::Aabb bounds;                    
    int lod = 0;
    double fadeStart = -1.0;                                                        
    bool replacesFar = false;
    std::shared_ptr<const terrain::GroundSurface> ground;
    std::unique_ptr<terrain::GroundPatch> groundPatch;
    float fadeWeight(double now) const;
    std::uint8_t farMask(double now) const;
};
                                                                                        
std::size_t morphGpuGround(GpuMesh& mesh, const terrain::GroundSource& from, const terrain::GroundSource& to = {});

GpuMesh makeGpuMesh(const pack::Mesh& mesh, glm::dvec3 origin, int lod, bool fill);

class CellMeshes {
public:
    void upload(grid::CellCoord cell, int lod, pack::Mesh mesh, gen::Instances plants, bool replacesFar);
    void evict(grid::CellCoord cell, Instancing& plants, double now, terrain::GroundSource target);
    struct Retiring {
        GpuMesh mesh;
        terrain::GroundSource target;
        float initialWeight;
        bool pending = true;
        float weight(double now) const {
            return pending ? initialWeight : float(glm::smoothstep(0.0, 0.65, now - mesh.fadeStart));
        }
    };
                                                                                            
                                                                                              
    using GroundLookup = std::function<terrain::GroundSource(glm::dvec3)>;
    std::size_t stream(std::size_t budget, Instancing& plants, double now, glm::dvec2 camera,
                       const GroundLookup& farGround = {});
    bool fading() const { return fading_; }
    bool busy() const { return !queue_.empty() || fading_; }                        
    int queued() const { return int(queue_.size()); }

    const std::unordered_map<std::uint64_t, GpuMesh>& cells() const { return cells_; }
    const std::unordered_map<std::uint64_t, GpuMesh>& leaving() const { return leaving_; }
    const std::unordered_map<std::uint64_t, Retiring>& retiring() const { return retiring_; }

private:
    struct Queued {
        grid::CellCoord cell;
        pack::Mesh data;
        gen::Instances plants;
        GpuMesh mesh;
        std::size_t done = 0;                   
    };
    std::size_t install(Queued& q, Instancing& plants, double now, const GroundLookup& farGround);

    std::unordered_map<std::uint64_t, GpuMesh> cells_;
    std::unordered_map<std::uint64_t, GpuMesh> leaving_;                                
    std::unordered_map<std::uint64_t, Retiring> retiring_;
    std::vector<Queued> queue_;
    bool fading_ = false;
};
