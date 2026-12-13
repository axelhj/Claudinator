                                                                                               
                                                                                            
                                                                                             
                                                                                        
                                                                                             
                                                                                               
                                                                              
#pragma once

#include "anim/rig.hpp"

#include <glm/glm.hpp>

#include <functional>
#include <vector>

namespace anim {

struct Paint {
    glm::vec3 color{1.0f};
    Material material = Material::TrimPaint;
};

struct Bind {
    glm::u8vec4 joints{0};
    glm::vec4 weights{1.0f, 0.0f, 0.0f, 0.0f};
};
inline Bind bind(int j) { return {glm::u8vec4(std::uint8_t(j), 0, 0, 0), {1.0f, 0.0f, 0.0f, 0.0f}}; }
                           
inline Bind bind(int a, int b, float t) {
    return {glm::u8vec4(std::uint8_t(a), std::uint8_t(b), 0, 0), {1.0f - t, t, 0.0f, 0.0f}};
}
                                                                   
Bind mix(const Bind& a, const Bind& b, float t);

class SkinBuilder {
public:
    struct Station {
        glm::vec3 c;                 
        float a, b;                                           
        Bind bind;
    };
                                                                              
    using PaintAt = std::function<Paint(glm::vec3 p, float theta)>;
                                                                                             
                                                 
    using ShapeAt = std::function<float(glm::vec3 c, float theta, float s)>;
    int detail = 1;

    explicit SkinBuilder(std::vector<SkinVertex>& out) : out_(out) {}

    void tri(const SkinVertex& a, const SkinVertex& b, const SkinVertex& c);
                                                                                          
    void tube(const std::vector<Station>& st, glm::vec3 A, glm::vec3 B, int around, const PaintAt& paint,
              bool capStart, bool capEnd, float square = 2.0f, const ShapeAt& shape = {});
                                                                                            
                                                                                     
    void surface(const std::function<glm::vec3(float, float)>& pos, int nu, int nv, glm::vec3 inside,
                 const Paint& paint, const std::function<Bind(glm::vec3)>& bindAt, bool twoSided = false);
    void ellipsoid(glm::vec3 c, glm::vec3 r, int around, int rings, const Paint& paint, const Bind& b);
                                                            
    void box(glm::vec3 c, glm::vec3 h, const glm::mat3& rot, const Paint& paint, const Bind& b);

private:
    std::vector<SkinVertex>& out_;
};

}                   
