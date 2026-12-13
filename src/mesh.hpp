                                                                                          
                                                                                             
                                                                                              
                                                                                 
#pragma once

#include "scene.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

                                                                                       
struct Frame {
    glm::vec3 origin{0.0f}, right{1, 0, 0}, up{0, 1, 0}, out{0, 0, 1};
    glm::vec3 at(float x, float y, float z = 0.0f) const {
        return origin + x * right + y * up + z * out;
    }
    glm::vec3 at(glm::vec3 p) const { return at(p.x, p.y, p.z); }
};

                                          
struct Rect {
    glm::vec2 min{0.0f}, max{0.0f};
    float w() const { return max.x - min.x; }
    float h() const { return max.y - min.y; }
    glm::vec2 centre() const { return (min + max) * 0.5f; }
    Rect inset(float d) const { return {min + d, max - d}; }
};

                                                                                            
                                                                                             
                                                                                      
struct Wall {
    Frame frame;
    float width;
};
std::array<Wall, 4> footprintWalls(glm::vec2 min, glm::vec2 max, float y);

                                                                                      
struct Repeat {
    int count;
    float step;               
    float centre(int i) const { return step * (float(i) + 0.5f); }
};
Repeat repeatAlong(float length, float pitch);

                                                                                       
enum Faces : unsigned {
    kRight = 1, kLeft = 2, kTop = 4, kBottom = 8, kFront = 16, kBack = 32,
    kAllFaces = 63, kNoBottom = kAllFaces & ~kBottom, kNoBack = kAllFaces & ~kBack,
};

class MeshBuilder {
public:
    explicit MeshBuilder(std::vector<Vertex>& out) : out_(out) {}

    Surface surface{Material::Concrete};                                                  
    std::uint32_t windowId = 0;                                                     
                                                                                               
                                                                                             
    std::optional<Surface> roofTrim;

    std::size_t size() const { return out_.size(); }
    std::vector<Vertex>& vertices() { return out_; }

                                                                                 
    void tri(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec2 ta, glm::vec2 tb, glm::vec2 tc);
    void quad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec2 ta, glm::vec2 tb,
              glm::vec2 tc, glm::vec2 td);
                                                                                     
    void quad(glm::vec3 c, glm::vec3 u, glm::vec3 v);
                                                                                               
    void box(glm::vec3 c, glm::vec3 h, unsigned faces = kAllFaces);
                                                                                      
    void beam(glm::vec3 a, glm::vec3 b, glm::vec3 u, glm::vec3 v);

                                                                                       
                                            
    void face(const Frame& f, Rect r, float z = 0.0f);
                                                                            
    void polygon(const Frame& f, const std::vector<glm::vec2>& pts, float z = 0.0f);
                                                                                             
    void block(const Frame& f, Rect r, float z0, float z1, unsigned faces = kNoBack);
                                                                                          
                                                                                        
    void insetFrame(const Frame& f, Rect outer, Rect hole, float depth);
                                                                                                 
                                                                                         
    void archedInset(const Frame& f, Rect outer, Rect hole, float depth, int segments = 8);
                                                                             
    static std::vector<glm::vec2> archOutline(Rect hole, int segments = 8);

                                                                                       
                                                                                              
                                                                                          
                                               
    void gableRoof(glm::vec2 min, glm::vec2 max, float y, float rise, bool ridgeAlongX,
                   float overhang = 0.0f, const Surface* gable = nullptr);
                                                                                             
    void hipRoof(glm::vec2 min, glm::vec2 max, float y, float rise, float overhang = 0.0f);

                                                               
    void cylinder(glm::vec3 base, float r, float h, int segments, bool caps = true);
    void cone(glm::vec3 base, float r, float h, int segments, bool cap = true);

                                                                                     
                                                                    
    void trimBand(glm::vec2 min, glm::vec2 max, float y0, float y1, float depth);

private:
    void push(glm::vec3 p, glm::vec3 n, glm::vec2 uv);
    std::vector<Vertex>& out_;
};
