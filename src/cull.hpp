                                                                                      
                                                                                             
                                                                                            
                                                        
#pragma once

#include "scene.hpp"

#include <glm/glm.hpp>

#include <array>
#include <limits>
#include <vector>

namespace cull {

struct Aabb {
    glm::vec3 min{std::numeric_limits<float>::max()};
    glm::vec3 max{std::numeric_limits<float>::lowest()};
    bool empty() const { return min.x > max.x; }
    Aabb offset(glm::vec3 d) const { return {min + d, max + d}; }
};

                                                            
template <class V>
Aabb bounds(const std::vector<V>& vertices) {
    Aabb b;
    for (const V& v : vertices) {
        b.min = glm::min(b.min, v.pos);
        b.max = glm::max(b.max, v.pos);
    }
    return b;
}

                                                                                               
struct Frustum {
    std::array<glm::vec4, 6> planes;
};

inline Frustum frustum(const glm::mat4& viewProj, bool zeroToOne = false) {
                                                                                        
    auto row = [&](int i) {
        return glm::vec4(viewProj[0][i], viewProj[1][i], viewProj[2][i], viewProj[3][i]);
    };
    const glm::vec4 r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);
    return {{r3 + r0, r3 - r0, r3 + r1, r3 - r1, zeroToOne ? r2 : r3 + r2, r3 - r2}};
}

                                                               
inline bool visible(const Frustum& f, const Aabb& b) {
    for (const glm::vec4& p : f.planes) {
                                                          
        const glm::vec3 c{p.x > 0 ? b.max.x : b.min.x, p.y > 0 ? b.max.y : b.min.y,
                          p.z > 0 ? b.max.z : b.min.z};
        if (p.x * c.x + p.y * c.y + p.z * c.z + p.w < 0.0f) return false;
    }
    return true;
}

}                   
