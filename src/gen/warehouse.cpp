                                                                                               
                                                                                             
                                                        
#include "gen/building.hpp"
#include "gen/office_roof.hpp"

#include <algorithm>
#include <array>

namespace gen {
namespace {

constexpr float kPlinth = 1.0f;
constexpr float kDockSill = 1.2f;                     
constexpr std::array<glm::vec3, 5> kCladding{{{0.85f, 0.86f, 0.88f}, {0.55f, 0.62f, 0.72f},
                                              {0.85f, 0.8f, 0.68f}, {0.55f, 0.6f, 0.5f},
                                              {0.75f, 0.32f, 0.26f}}};
const Surface kConcrete{Material::Concrete, {0.75f, 0.74f, 0.7f}};

                                                                                               
                                      
Footprint sub(const Footprint& f, int front, float u0, float u1, float d0, float d1) {
    const Frame w = footprintWalls(f.min, f.max, 0.0f)[std::size_t(front)].frame;
    const glm::vec3 a = w.at(u0, 0, -d0), b = w.at(u1, 0, -d1);
    return {glm::min(glm::vec2(a.x, a.z), glm::vec2(b.x, b.z)),
            glm::max(glm::vec2(a.x, a.z), glm::vec2(b.x, b.z))};
}

}              

WarehouseParams randomWarehouse(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    WarehouseParams p;
    p.seed = seed;
    p.front = front;
    const Footprint f = lot.inset(r.uniform(0.5f, 1.5f));
    const float W = footprintWalls(f.min, f.max, 0.0f)[std::size_t(front)].width;
    const float D = (front == 0 || front == 2) ? f.size().y : f.size().x;
    const float apron = 2.2f;                                      
    const float depth = apron + (D - apron) * r.uniform(0.75f, 1.0f);
    const float aw = W >= 16.f && r.chance(0.75f) ? r.uniform(7.0f, 10.0f) : 0.0f;
    const bool annexLeft = r.chance(0.5f);
    p.hall = annexLeft ? sub(f, front, aw, W, apron, depth) : sub(f, front, 0.0f, W - aw, apron, depth);
    if (aw > 0.0f) {
        const float ad = std::min(depth, apron + r.uniform(7.0f, 11.0f));
        p.annex = annexLeft ? sub(f, front, 0.0f, aw, apron, ad) : sub(f, front, W - aw, W, apron, ad);
    }
    p.height = r.uniform(7.0f, 10.0f);
    const float hallW = W - aw;
    p.docks = std::clamp(int((hallW - 2.0f) / 4.5f), 1, 4);
    p.cladding = {Material::CorrugatedSteel, r.pick(kCladding)};
    p.skylights = r.chance(0.7f);

    FacadeSpec& a = p.annexFacade;
    a.floors = 2;
    a.groundHeight = 3.8f;
    a.floorHeight = 3.5f;
    a.a = a.b = randomWindow(r, WindowKind::Ribbon);
    a.bay = 3.0f;
    a.wall = a.groundWall = r.chance(0.5f) ? kConcrete : Surface{Material::Brick, {0.8f, 0.72f, 0.66f}};
    a.door = true;
    a.doorSpec = defaultWindow(WindowKind::Storefront);
    a.doorSpec.door = true;
    a.seed = rng::hash(seed, 3);
    return p;
}

void generateWarehouse(MeshBuilder& m, const WarehouseParams& p, int lod) {
    const auto walls = footprintWalls(p.hall.min, p.hall.max, 0.0f);
    const Wall& fw = walls[std::size_t(p.front)];
    WindowSpec dock = defaultWindow(WindowKind::RollUp);
    dock.width = 3.0f, dock.height = 3.2f, dock.sill = kDockSill;
    const float cellTop = kDockSill + dock.height + 0.6f;
    const float step = (fw.width - 2.0f) / float(p.docks);                               
    std::vector<float> doorX;
    for (int i = 0; i < p.docks; ++i) doorX.push_back(1.0f + step * (float(i) + 0.5f));

    for (int i = 0; i < 4; ++i) {
        const Wall& w = walls[std::size_t(i)];
        std::vector<Opening> openings;
        if (i == p.front && lod < 2)
            for (const float x : doorX)
                openings.push_back({{{x - 2.0f, 0.0f}, {x + 2.0f, cellTop}}, dock, 0});
        wallWithOpenings(m, w, p.height, openings, p.cladding, lod);
        if (lod < 2) {                                                       
            m.surface = kConcrete;
            m.block(w.frame, {{0, 0}, {w.width, kPlinth}}, 0.0f, 0.06f, kFront | kTop);
        }
    }
    constexpr glm::vec3 livery[]={{1.f,.46f,.075f},{.025f,.5f,.64f},{.82f,.12f,.064f},{.12f,.27f,.63f}};
    const auto stripe=livery[p.seed%4];
    m.surface={Material::TrimPaint,stripe};
    for (const Wall& w : walls)
        m.face(w.frame, {{0,p.height-1.42f},{w.width,p.height-.72f}},.038f);
    const auto service = hallStairs(p.hall);
    flatRoof(m, p.hall, p.height, .7f, p.cladding, lod, &service);
    if (lod < 2) drawEntry(m, service, p.height, true, lod);

    if (lod == 2) {
        m.surface = {Material::CorrugatedSteel, {0.4f, 0.42f, 0.45f}};                         
        for (const float x : doorX)
            m.face(fw.frame, {{x - dock.width * 0.5f, kDockSill}, {x + dock.width * 0.5f, kDockSill + dock.height}}, 0.03f);
    } else {
        const Frame& f = fw.frame;
        m.surface = {Material::Aluminum, {0.3f, 0.3f, 0.32f}};                          
        m.block(f, {{doorX.front() - 2.2f, cellTop + 0.1f}, {doorX.back() + 2.2f, cellTop + 0.3f}}, 0.0f, 2.0f);
        if (lod == 0) {
            int bay=0;
            for (const float x : doorX) {
                ++bay;
                m.surface={Material::TrimPaint,{1.f,.65f,.06f}};
                for (float side : {-1.f,1.f}) {
                    const float edge=x+1.62f*side;
                    m.block(f,{{edge-.085f,0},{edge+.085f,1.43f}},.28f,.47f);
                    m.surface={Material::TrimPaint,{.06f,.06f,.07f}};
                    m.face(f,{{edge-.085f,.81f},{edge+.085f,1.f}},.48f);
                    m.surface={Material::TrimPaint,{1.f,.65f,.06f}};
                }
                // High-contrast bay numbers above the canopy lip.
                m.surface={Material::TrimPaint,stripe};
                m.block(f,{{x-.44f,cellTop+.1f},{x+.44f,cellTop+1.f}},1.94f,2.025f);
                constexpr int digits[]={0,6,91,79,102};
                constexpr float offsets[][2]={{0,.3f},{.16f,.15f},{.16f,-.15f},{0,-.3f},
                                               {-.16f,-.15f},{-.16f,.15f},{0,0}};
                m.surface={Material::TrimPaint,{1.27f,1.27f,1.19f}};
                for (int k=0;k<7;++k) if (digits[bay] & (1<<k)) {
                    const glm::vec2 c(x+offsets[k][0],cellTop+.55f+offsets[k][1]);
                    const glm::vec2 half=k%3==0 ? glm::vec2(.15f,.042f) : glm::vec2(.042f,.14f);
                    m.face(f,{c-half,c+half},2.038f);
                }
                m.surface = {Material::Asphalt, {0.5f, 0.5f, 0.5f}};                   
                m.block(f, {{x - 1.35f, 0.7f}, {x - 1.1f, 1.15f}}, 0.06f, 0.2f);
                m.block(f, {{x + 1.1f, 0.7f}, {x + 1.35f, 1.15f}}, 0.06f, 0.2f);
                m.surface = {Material::TrimPaint, {0.12f, 0.12f, 0.13f}};              
                m.block(f, {{x - 1.75f, kDockSill}, {x - 1.5f, kDockSill + dock.height}}, 0.0f, 0.25f);
                m.block(f, {{x + 1.5f, kDockSill}, {x + 1.75f, kDockSill + dock.height}}, 0.0f, 0.25f);
            }
        }
        if (p.skylights) {                                 
            const Footprint roof = p.hall.inset(3.0f);
            const Repeat rx = repeatAlong(roof.size().x, 7.0f), rz = repeatAlong(roof.size().y, 9.0f);
            for (int i = 0; i < rx.count; ++i)
                for (int j = 0; j < rz.count; ++j) {
                    const glm::vec2 c = roof.min + glm::vec2(rx.centre(i), rz.centre(j));
                    m.surface = {Material::Aluminum, {0.7f, 0.7f, 0.7f}};
                    if (c.x > service.min.x - 1.1f && c.y < service.max.y + 1.75f) continue;
                    m.box({c.x, p.height + 0.2f, c.y}, {0.7f, 0.2f, 1.3f}, kNoBottom & ~kTop);
                    m.surface = {Material::Glass, {0.7f, 0.8f, 0.85f}};
                    m.quad({c.x, p.height + 0.4f, c.y}, {0, 0, 1.3f}, {0.7f, 0, 0});
                }
        }
    }

    if (p.annex.size().x <= 0.0f) {
        // A ground-level personnel door in the first raised loading shutter.
        const float x = doorX.front();
        m.surface = {Material::Aluminum, {.22f, .24f, .27f}};
        m.block(fw.frame, {{x - .72f, 0}, {x + .72f, 2.32f}}, .08f, .15f);
        m.surface = {Material::TrimPaint, {.24f, .41f, .46f}};
        m.face(fw.frame, {{x - .63f, 0}, {x + .63f, 2.22f}}, .16f);
        m.surface = {Material::Aluminum};
        m.block(fw.frame, {{x + .32f, 1}, {x + .55f, 1.06f}}, .16f, .24f);
        return;
    }
    facadeAround(m, p.annex, p.annexFacade, p.front, lod);
    const float ah = facadeHeight(p.annexFacade);
    const auto stairs = annexStairs(p.annex, false, p.hall.centre().x > p.annex.centre().x, 1.92f);
    flatRoof(m, p.annex, ah, .8f, p.annexFacade.wall, lod, &stairs);
    if (lod < 2) drawEntry(m, stairs, ah, true, lod);
}

}                  
