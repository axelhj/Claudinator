                                                                                          
                                                                           
#include "gen/building.hpp"

#include <array>

namespace gen {
namespace {

constexpr std::array<glm::vec3, 5> kWalls{{{0.62f, 0.2f, 0.16f},
                                           {0.9f, 0.88f, 0.82f},
                                           {0.55f, 0.6f, 0.5f},
                                           {0.6f, 0.5f, 0.38f},
                                           {0.72f, 0.78f, 0.85f}}};

}              

ShedParams randomShed(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    ShedParams p;
    p.seed = seed;
    p.front = front;
    p.garage = r.chance(0.3f);
    const float width = p.garage ? r.uniform(3.4f, 6.2f) : r.uniform(2.0f, 3.6f);
    const float depth = p.garage ? r.uniform(5.6f, 6.6f) : r.uniform(2.0f, 3.2f);
    p.eave = p.garage ? r.uniform(2.5f, 2.9f) : r.uniform(2.0f, 2.3f);
    p.rise = r.uniform(0.5f, 1.3f);
                                                                                
    const bool alongX = front == 0 || front == 2;
    const glm::vec2 size = alongX ? glm::vec2(width, depth) : glm::vec2(depth, width);
    const glm::vec2 room = glm::max(lot.size() - size - 2.0f, glm::vec2(0.0f));
    glm::vec2 min = lot.min + 1.0f;
    const float along = r.chance(0.5f) ? 0.0f : 1.0f, back = r.uniform(0.0f, 0.25f);
    if (alongX) min += glm::vec2(along * room.x, (front == 0 ? back : 1.0f - back) * room.y);
    else min += glm::vec2((front == 1 ? back : 1.0f - back) * room.x, along * room.y);
    p.box = {min, min + size};
    p.wall = {Material::Clapboard, r.pick(kWalls)};
    p.roof = r.chance(0.6f) ? Surface{Material::Shingles, glm::vec3(r.uniform(0.6f, 1.0f))}
                            : Surface{Material::StandingSeam, {0.55f, 0.57f, 0.6f}};
    p.carport = p.garage && Rng(rng::hash(seed, 0xCA6)).chance(0.5f);                   
    return p;
}

std::vector<LocalBox> carportBoxes(const ShedParams& p) {
    std::vector<LocalBox> out;
    const float h = p.eave;
    for (const glm::vec2 c : {p.box.min + 0.15f, glm::vec2(p.box.max.x - 0.15f, p.box.min.y + 0.15f), p.box.max - 0.15f,
                              glm::vec2(p.box.min.x + 0.15f, p.box.max.y - 0.15f)})
        out.push_back({{c.x - 0.13f, 0.0f, c.y - 0.13f}, {c.x + 0.13f, h, c.y + 0.13f}});                              
    out.push_back({{p.box.min.x - 0.2f, h, p.box.min.y - 0.2f}, {p.box.max.x + 0.2f, h + 0.25f, p.box.max.y + 0.2f}});
    return out;
}

void generateShed(MeshBuilder& m, const ShedParams& p, int lod) {
    const glm::vec2 c = p.box.centre(), h = p.box.size() * 0.5f;
    const bool ridgeX = p.front == 1 || p.front == 3;
    if (p.carport) {
        m.surface = {Material::TrimPaint, p.wall.tint};
        const auto boxes = carportBoxes(p);
        for (std::size_t i = 0; i + 1 < boxes.size(); ++i) {
            const auto& b = boxes[i];
            const glm::vec3 post = (b.min + b.max) * 0.5f;
            m.box(post, (b.max - b.min) * 0.5f, kNoBottom);
            const glm::vec3 axis = ridgeX ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
            const float sign = glm::dot(post - glm::vec3(c.x, 0, c.y), axis) < 0.0f ? 1.0f : -1.0f;
            const glm::vec3 joint(post.x, p.eave - 0.48f, post.z);
            m.beam(joint, joint + axis * (sign * 0.54f) + glm::vec3(0, .48f, 0),
                   {0.06f, 0, 0.06f}, {0, 0.09f, 0});
        }
        const auto& roof = boxes.back();
        m.box((roof.min + roof.max) * 0.5f, (roof.max - roof.min) * 0.5f, kAllFaces & ~kTop);
        m.surface = {Material::StandingSeam, p.roof.tint * 0.76f};
        const glm::vec2 along = ridgeX ? glm::vec2(0.20f, 0) : glm::vec2(0, 0.20f);
        m.gableRoof(p.box.min - along, p.box.max + along, roof.max.y, .52f * p.rise,
                    ridgeX, .20f, &p.wall);
        return;
    }
    m.surface = p.wall;
    const int sideIndex=(p.front+1)%4;
    const Wall side=footprintWalls(p.box.min,p.box.max,0)[sideIndex];
    const Rect pane{{side.width*.5f-.27f,1.18f},{side.width*.5f+.27f,1.62f}};
    constexpr unsigned face[]={kFront,kRight,kBack,kLeft};
    m.box({c.x, p.eave * 0.5f, c.y}, {h.x, p.eave * 0.5f, h.y}, lod ? kNoBottom : kNoBottom & ~face[sideIndex]);
    if (!lod) m.insetFrame(side.frame,{{0,0},{side.width,p.eave}},pane,.055f);
    m.surface = p.roof;
    if (lod == 0) m.roofTrim = Surface{Material::TrimPaint, {0.93f, 0.92f, 0.88f}};
    m.gableRoof(p.box.min, p.box.max, p.eave, p.rise * (ridgeX ? h.y : h.x), ridgeX, 0.2f, &p.wall);
    m.roofTrim.reset();
    if (lod == 2) return;
    const Wall w = footprintWalls(p.box.min, p.box.max, 0.0f)[std::size_t(p.front)];
    const float dw = p.garage ? std::min(w.width - 0.6f, 2.8f) : 0.9f;
    const float x0 = (w.width - dw) * 0.5f, top = p.garage ? 2.1f : 1.9f;
    m.surface = p.garage ? Surface{Material::TrimPaint, {0.9f, 0.9f, 0.88f}}
                         : Surface{Material::TrimPaint, p.wall.tint * 0.6f};
    m.block(w.frame, {{x0, 0.0f}, {x0 + dw, top}}, 0.0f, 0.04f);
    if (lod == 1) return;
                                                       
    m.surface = {Material::TrimPaint, {0.93f, 0.92f, 0.88f}};
    for (const Wall& s : footprintWalls(p.box.min, p.box.max, 0.0f))
        m.block(s.frame, {{0.0f, 0.0f}, {0.1f, p.eave}}, 0.0f, 0.03f);
    for (auto r:{Rect{pane.min-glm::vec2(.08f,.08f),{pane.max.x+.08f,pane.min.y}},
                 Rect{{pane.min.x-.08f,pane.max.y},pane.max+.08f}})
        m.block(side.frame,r,0.f,.03f);
    for (auto x:{pane.min.x-.08f,pane.max.x})
        m.block(side.frame,{{x,pane.min.y},{x+.08f,pane.max.y}},0.f,.03f);
    m.surface = {Material::Glass};
    m.windowId=windowId(p.seed,Glass::Home);
    m.face(side.frame,pane,-.025f);
    m.windowId=0;
}

}                  
