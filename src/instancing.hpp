// Instanced plants (GL): one vertex buffer per plant model and LOD (gen::plantMesh), one
// instance buffer per streamed cell (gen::Instances). Each instance group (one model in one
// chunk) is culled by its box and drawn with glDrawArraysInstancedBaseInstance, its mesh LOD
// chosen by the distance from the camera. Visible groups are drawn near to far, first every
// group's opaque triangles, then every group's cut-out cards, so the depth test rejects cards
// hidden behind nearer crowns before their (costly) shader runs. pbr.vert / shadow.vert apply the instance transform when
// uInstanced is set.
#pragma once

#include "cull.hpp"
#include "gen/plants.hpp"
#include "gl.hpp"
#include "grid.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

class Instancing {
public:
    void init();  // builds and uploads every model mesh
    void uploadCell(grid::CellCoord cell, int lod, const gen::Instances& instances);
    void evictCell(grid::CellCoord cell);
    // Plaza-relative instances standing at `origin` (the `plants` view row).
    void setShowcase(const gen::Instances& instances, glm::dvec3 origin);
    void setShowcaseOrigin(glm::dvec3 origin) { showcase_.origin = origin; }

    struct Counts {
        long long instances = 0, triangles = 0;
    };
    // Draws every visible group with `program` (uniforms uOffset, uInstanced); the mesh LOD
    // follows the distance from `eye` (render space, the camera even in shadow passes).
    // `shadowPass` skips models that cast no shadow and draws trees as billboards from
    // gen::kShadowNear.
    Counts draw(const gl::Program& program, const glm::mat4& viewProj, glm::dvec3 renderOrigin,
                glm::vec3 eye, bool shadowPass) const;
    std::size_t cells() const { return cells_.size(); }
    // Draws one model's mesh as a single instance at the origin (impostor bakes).
    void drawModel(gen::Model m, int lod, const gl::Program& program) const;

private:
    struct Set {
        gl::Buffer buffer;
        gen::Instances instances;  // groups (data is only kept on the GPU)
        glm::dvec3 origin{0.0};
        int lod = 0;
    };
    struct ModelMesh {
        gl::Buffer vertices;
        GLsizei count = 0, opaque = 0;  // [0, opaque) opaque, [opaque, count) cut-out
        cull::Aabb bounds;
    };
    struct Draw {  // a visible group
        const Set* set;
        const gen::InstanceGroup* group;
        const ModelMesh* mesh;
        glm::vec3 offset;
        float distance;
    };
    static Set makeSet(const gen::Instances& instances, glm::dvec3 origin, int lod);
    void collect(const Set& s, const cull::Frustum& f, glm::dvec3 renderOrigin, glm::vec3 eye,
                 bool shadowPass, std::vector<Draw>& out) const;

    std::array<std::array<ModelMesh, gen::kPlantLods>, gen::kModelCount> models_;
    std::unordered_map<std::uint64_t, Set> cells_;
    Set showcase_;
    gl::VertexArray vao_;  // Vertex at binding 0, Instance at binding 1 (divisor 1)
    gl::Buffer unitInstance_;  // one instance: origin, no turn, scale 1
};
