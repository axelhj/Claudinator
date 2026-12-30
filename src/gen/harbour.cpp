#include "gen/harbour.hpp"

#include "gen/boat.hpp"
#include "gen/cargo_port.hpp"
#include "mesh.hpp"
#include "rng.hpp"

#include <array>

namespace gen {
namespace {

constexpr Surface kConcrete{Material::Concrete, {0.72f, 0.72f, 0.65f}};
constexpr Surface kPaint{Material::TrimPaint, {0.95f, 0.64f, 0.15f}};
constexpr Surface kSteel{Material::TrimPaint, {0.62f, 0.17f, 0.09f}};
constexpr Surface kBlack{Material::Rubber, {0.27f, 0.27f, 0.26f}};
constexpr Surface kTimber{Material::Clapboard, {0.42f, 0.32f, 0.21f}};
constexpr Surface kFloat{Material::StandingSeam, {0.42f, 0.52f, 0.55f}};
constexpr std::array<glm::vec3, 6> kContainers{{{0.52f, 0.18f, 0.10f}, {0.30f, 0.49f, 0.53f},
    {0.50f, 0.39f, 0.17f}, {0.38f, 0.48f, 0.22f}, {0.55f, 0.39f, 0.33f}, {0.18f, 0.30f, 0.45f}}};

struct Scene {
    const town::Harbour& harbour;
    grid::CellCoord cell;
    glm::dvec2 origin;
    int lod;
    std::vector<Vertex>* mesh;
    CellColliders* collision;

    bool owns(glm::vec3 p) const {
        const glm::dvec2 w = harbour.at(p.x, p.z);
        return grid::cellAt(w.x, w.y) == cell;
    }
    glm::vec3 point(glm::vec3 p) const {
        const glm::dvec2 w = harbour.at(p.x, p.z) - origin;
        return {float(w.x), p.y, float(w.y)};
    }
    void move(std::vector<Vertex>& v, std::size_t start) const {
        const glm::vec2 along(harbour.along()), sea(harbour.sea);
        for (std::size_t i = start; i < v.size(); ++i) {
            v[i].pos = point(v[i].pos);
            const glm::vec2 n = v[i].normal.x * along + v[i].normal.z * sea;
            v[i].normal = {n.x, v[i].normal.y, n.y};
        }
    }
    template <typename Build>
    void part(glm::vec3 owner, Build&& build) const {
        if (!mesh || !owns(owner)) return;
        const auto start = mesh->size();
        MeshBuilder m(*mesh);
        build(m);
        move(*mesh, start);
    }
    void box(glm::vec3 at, glm::vec3 half, Surface surface, bool solid = true) const {
        part(at, [&](MeshBuilder& m) { m.surface = surface; m.box(at, half); });
        if (solid && collision && owns(at)) collision->boxes.push_back({point(at), half, glm::vec2(harbour.sea)});
    }
    void ramp(float x, float z0, float z1, float top, float bottom) const {
        const glm::vec3 centre(x, (top + bottom) * 0.5f, (z0 + z1) * 0.5f);
        if (!owns(centre)) return;
        const glm::vec3 a(x - 1.65f, top, z0), b(x + 1.65f, top, z0);
        const glm::vec3 c(x + 1.65f, bottom, z1), d(x - 1.65f, bottom, z1);
        part(centre, [&](MeshBuilder& m) {
            m.surface = kFloat;
            m.quad(a, d, c, b, {0, 0}, {0, 1}, {1, 1}, {1, 0});
        });
        if (collision)
            for (const auto p : {a, d, c, a, c, b}) collision->triangles.push_back(point(p));
    }
    void boat(glm::vec3 at, BoatKind kind, bool sideways, std::uint64_t seed) const {
        const bool cargo = kind == BoatKind::Freighter;
        part(at, [&](MeshBuilder& m) {
            const auto start = m.size();
            addBoat(m, kind, seed, lod);
            for (std::size_t i = start; i < m.size(); ++i) {
                Vertex& v = m.vertices()[i];
                if (sideways) {
                    v.pos = {v.pos.z, v.pos.y, -v.pos.x};
                    v.normal = {v.normal.z, v.normal.y, -v.normal.x};
                }
                v.pos += at;
            }
        });
        if (!collision || !owns(at)) return;
        const BoatSize size = boatSize(kind);
        const glm::vec2 forward(sideways ? harbour.along() : harbour.sea);
        const glm::vec3 half(size.beam * 0.45f, (size.deck + size.draft) * 0.5f, size.length * 0.42f);
        collision->boxes.push_back({point(at) + glm::vec3(0, (size.deck - size.draft) * 0.5f, 0), half, forward});
        if (cargo) collision->boxes.push_back({point(at + glm::vec3(0, 9.2f, 0)), {8.6f, 4.0f, 42.0f}, forward});
    }
};

void shed(const Scene& s, float u, float v, float y, float halfW, float halfD, float height, glm::vec3 tone) {
    s.box({u, y + height * 0.5f, v}, {halfW, height * 0.5f, halfD}, {Material::CorrugatedSteel, tone});
    s.box({u, y + height + 0.17f, v}, {halfW + 0.42f, 0.17f, halfD + 0.45f},
          {Material::StandingSeam, glm::vec3(0.42f, 0.46f, 0.47f)}, false);
    if (s.harbour.terminal())
        return quay::distribution(s,u,v,y,halfW,halfD,height,rng::hash(0x54ED,int(u),int(v)));
    for (float x = -halfW + 4.0f; x < halfW - 2.0f; x += 8.0f)
        s.box({u + x, y + height * 0.36f, v + halfD}, {2.35f, height * 0.36f, 0.10f},
              {Material::CorrugatedSteel, {0.24f, 0.25f, 0.27f}}, false);
}

void bollards(const Scene& s, float z, float y, int count, float pitch) {
    for (int i = 0; i < count; ++i) {
        const float u = (float(i) - float(count - 1) * 0.5f) * pitch;
        s.box({u, y + 0.22f, z}, {0.16f, 0.22f, 0.16f}, kSteel);
        s.box({u, y + 0.45f, z}, {0.24f, 0.08f, 0.19f}, kBlack, false);
    }
}

void crane(const Scene& s, float u, float deck) {
    for (const float x : {u - 10.5f, u + 10.5f})
        for (const float z : {1.0f, 35.0f}) {
            s.box({x, deck + 0.5f, z}, {1.7f, 0.5f, 2.0f}, kBlack);
            s.box({x, deck + 15.0f, z}, {0.82f, 15.0f, 0.82f}, kSteel);
        }
    for (const float z : {1.0f, 35.0f})
        s.box({u, deck + 29.0f, z}, {11.6f, 1.05f, 0.85f}, kSteel);
    for (float x : {u - 6.0f, u + 6.0f})
        s.box({x, deck + 29.8f, 31.0f}, {0.64f, 0.88f, 54.0f}, kSteel, false);
    s.box({u, deck + 32.1f, 6}, {5.4f, 1.5f, 4.1f}, kPaint);
    s.box({u, deck + 28.5f, 69}, {2.1f, 0.9f, 2.7f}, kPaint);
    if (s.lod < 2)
        for (const float x : {u - 1.7f, u + 1.7f})
            s.box({x, deck + 22.0f, 69}, {0.038f, 6.1f, 0.038f}, kBlack, false);
    s.box({u, deck + 15.6f, 69}, {1.42f, 0.28f, 5.85f}, kPaint, false);
}

void terminal(const Scene& s, std::uint64_t seed) {
    const float y = float(s.harbour.deck);
    s.box({0, y - 2.7f, -44.0f}, {190.0f, 2.7f, 97.0f}, kConcrete);
    s.box({0, y - 5.2f, 50.2f}, {190.0f, 5.2f, 1.1f}, kConcrete);
    for (const float v : {1.0f, 35.0f})
        s.box({0, y + 0.025f, v}, {180.0f, 0.025f, 0.12f}, kBlack, false);
    bollards(s, 48.5f, y, 24, 15.5f);
    for (const float u : {-97.0f, 74.0f, 137.0f}) crane(s, u, y);
    s.boat({-90, 0, 68}, BoatKind::Freighter, true, rng::hash(seed, 0xD0C, 0));
    s.boat({90, 0, 68}, BoatKind::Freighter, true, rng::hash(seed, 0xD0C, 1));

    Rng r(rng::hash(seed, 0x7E441));
    for (int row = 0; row < 6; ++row)
        for (int col = -13; col <= 13; ++col) {
            if (std::abs(col) < 2 || !r.chance(0.82f)) continue;
            const float u = float(col) * 13.55f;
            const float v = -16.0f - float(row) * 8.3f;
            const unsigned count = 1 + r.below(4);
            for (unsigned tier = 0; tier < count; ++tier) {
                const auto tint = kContainers[r.below(kContainers.size())];
                s.box({u, y + 1.29f + 2.59f * float(tier), v}, {6.05f, 1.29f, 1.22f},
                      {Material::CorrugatedSteel, tint});
            }
        }
    shed(s, -103, -106, y, 48, 21, 12, {0.65f, 0.65f, 0.61f});
    shed(s, 99, -107, y, 49, 21, 10, {0.53f, 0.59f, 0.62f});
    s.box({0, y + 0.012f, -99.5f}, {6.5f, 0.012f, 41.45f}, {Material::Asphalt, glm::vec3(0.8f)}, false);
}

void cargoTerminal(const Scene& s,std::uint64_t seed) {
    const float y=float(s.harbour.deck);
    const auto key=rng::hash(seed,0xCE71,int(s.harbour.shore.x),int(s.harbour.shore.y));
    // Keep ownership local even on long quays. Each slab lives with its
    // wheel contact surface, close to the vehicle that streams it.
    for (int i=-6;i<6;++i) {
        const float u=72.f*i+36.f;
        for (int j=0;j<5;++j) {
            const float floor=j<4 ? -1.f : -10.f;
            const float tone=.61f+.012f*float(rng::hash(key,i,j)%5);
            s.box({u,(y+floor)*.5f,-235.f+64.f*j},{36.f,(y-floor)*.5f,32.f},
                  {Material::Concrete,{tone,tone,tone*.94f}});
        }
        quay::quayside(s,u,y);
        for (float v : {5.f,42.f}) s.box({u,y+.031f,v},{36.f,.031f,.155f},cargo::steel,false);
        s.box({u,y+.012f,51.f},{36.f,.012f,.28f},cargo::warning,false);
        for (int k=-2;k<2;++k) s.box({u+9.f+k*18.f,.8f,53.42f},{.85f,2.88f,.5f},cargo::rubber);
    }
    bollards(s,49.5f,y,48,18.f);
    cargo::entrance(s,y);
    Rng r(key);
    const int empty=r.range(-2,2);
    for (int i=-2;i<=2;++i) {
        const float u=171.f*i;
        const Surface paint{Material::TrimPaint,(i<1) ? glm::vec3(.72f,.19f,.075f) : glm::vec3(.045f,.38f,.46f)};
        for (float dx : {-26.f,32.f})
            cargo::gantry(s,u+dx,y,paint,i!=empty && dx>0,2*(i+2)+(dx>0 ? 2 : 1));
        if (i!=empty) s.boat({u,0,68},BoatKind::Freighter,true,rng::hash(key,i));
    }
    for (int sign : {-1,1}) {
        for (int i=0;i<3;++i) {
            const float x=sign*(77.f+134.f*i);
            for (float z : {-72.f,-154.f}) cargo::stacks(s,x,y,z,rng::hash(key,sign,i,int(z)));
            for (float z:{-104.f,-185.f}) quay::floodlights(s,x+sign*58.f,y,z);
            if (i==2) cargo::tankFarm(s,x,y);
            else shed(s,x,-236.f,y,54.f,24.f,i==0 ? 13.f : 11.f,{.55f,.61f,.65f});
        }
    }
}

void marina(const Scene& s, std::uint64_t seed) {
    const float y = float(s.harbour.deck);
    constexpr float floatTop = 0.83f;
    s.box({0, y - 0.14f, 3.0f}, {79.0f, 0.14f, 5.4f}, kTimber);
    s.box({0, y - 0.21f, -33.0f}, {79.0f, 0.21f, 30.75f}, kConcrete);
    bollards(s, 7.7f, y, 15, 10.0f);
    for (const float u : town::kMarinaPiers) {
        for (const float z : {1.0f, 48.0f, 78.0f})
            s.box({u, -0.4f, z}, {0.18f, 2.5f, 0.18f}, kTimber);
        s.ramp(u, 8.2f, 22.0f, y, floatTop);
        s.box({u, floatTop - 0.21f, 52.0f}, {1.58f, 0.21f, 30.0f}, kTimber);
        for (int i = 0; i < town::kMarinaBerthRows; ++i) {
            const float z = town::marinaFinger(i);
            s.box({u, floatTop - 0.20f, z}, {8.4f, 0.20f, 0.76f}, kTimber);
            for (const float x : {u - 7.8f, u + 7.8f})
                s.box({x, 0.35f, z}, {0.15f, 1.4f, 0.15f}, kTimber);
        }
    }
    shed(s, -54, -44, y, 18, 12, 6.5f, {0.40f, 0.57f, 0.60f});
    shed(s, -19, -37, y, 9.5f, 7.1f, 4.2f, {0.68f, 0.53f, 0.36f});
    s.box({-19, y + 2.15f, -29.8f}, {6.1f, 0.86f, 0.12f}, {Material::Glass, {0.50f, 0.64f, 0.67f}}, false);
    s.box({-19, y + 3.2f, -29.55f}, {6.7f, 0.12f, 0.49f}, {Material::TrimPaint, {0.28f, 0.33f, 0.45f}}, false);
    shed(s, 52, -25, y, 8.3f, 6.5f, 4.8f, {0.76f, 0.74f, 0.61f});
    s.box({52, y + 3.3f, -18.4f}, {5.9f, 0.59f, 0.12f}, {Material::Glass, {0.47f, 0.57f, 0.64f}}, false);
    s.box({62, y + 3.3f, -14.9f}, {0.05f, 3.3f, 0.05f}, {Material::Aluminum, glm::vec3(0.7f)});
    s.box({62.7f, y + 6.08f, -14.9f}, {0.73f, 0.37f, 0.03f}, {Material::Cloth, {0.10f, 0.40f, 0.54f}}, false);
    for (int i = 0; i < 4; ++i) {
        const float u = 16.0f + 9.5f * float(i);
        for (const float z : {-46.0f, -40.0f})
            for (const float x : {u - 1.2f, u + 1.2f})
                s.box({x, y + 0.48f, z}, {0.11f, 0.48f, 0.18f}, kSteel);
        s.boat({u, y + 2.25f, -43.0f}, BoatKind::Sail, false, rng::hash(seed, 0xA6D, i));
    }
}

// Concrete settles lower over thick piles. Keep bollards and rubber fenders
// on the outside edge so the boat can leave in either direction.
void concretePier(const Scene& s, const terrain::Island& land, float len, float top) {
    constexpr Surface face{Material::Concrete,{.66f,.66f,.63f}};
    constexpr Surface wet{Material::Concrete,{.37f,.41f,.39f}};
    s.box({0,top-.24f,len*.5f},{.98f,.24f,len*.5f},face);
    const int bays=int(std::ceil(len/4.5f));
    for (int i=0; i<=bays; ++i) {
        const float z=.62f+(len-1.24f)*i/bays;
        const float toe=float(land.groundBeforeRoadCuts(s.harbour.at(0.,z)))-.9f;
        s.box({0,(toe+top-.45f)*.5f,z},{.73f,(top-.45f-toe)*.5f,.39f},wet);
        if (!s.lod) {
            s.box({-1.f,top-.36f,z},{.07f,.4f,.12f},kBlack,false);
            s.box({-.76f,top+.16f,z},{.064f,.16f,.064f},kBlack,false);
            s.box({-.76f,top+.32f,z},{.09f,.044f,.19f},kPaint,false);
        }
    }
}

// One open boat bay alongside a continuous walk. The pier enters through
// the door at the back. The tall gable clears a fishing launch's antenna.
void boathouse(const Scene& s, const terrain::Island& land, const terrain::Landing& dock) {
    constexpr glm::vec3 colours[]={{.58f,.13f,.094f},{.24f,.39f,.39f},{.62f,.47f,.29f},{.25f,.31f,.42f}};
    const Surface siding{Material::Clapboard,colours[(dock.seed>>16)%4]};
    constexpr Surface trim{Material::TrimPaint,{.88f,.84f,.72f}};
    constexpr Surface pane{Material::Glass,{.20f,.34f,.39f}};
    const float top=float(dock.deck), sill=top-.23f, eaves=top+3.99f;
    const float rear=float(dock.length)-7.35f, front=float(dock.length)+2.12f;
    const float centre=(front+rear)*.5f, depth=(front-rear)*.5f;
    const float mid=(sill+eaves)*.5f, half=(eaves-sill)*.5f;
    for (float side : {-1.f,1.f}) {
        const float x=2.f+side*3.18f;
        s.box({x,mid,centre},{.075f,half,depth},siding);
        for (float z : {rear+.1f,centre,front-.1f}) {
            const float floor=float(land.groundBeforeRoadCuts(s.harbour.at(x,z)))-.8f;
            s.box({x,(floor+eaves)*.5f,z},{.11f,(eaves-floor)*.5f,.11f},kTimber);
            if (s.lod<2) s.box({x+side*.12f,mid,z},{.027f,half,.105f},trim,false);
        }
        if (s.lod<2) for (float offset : {-2.34f,2.34f}) {
            const auto glass=glm::vec3(x+.108f*side,top+2.28f,centre+offset);
            s.box(glass,{.026f,.48f,1.02f},pane,false);
            for (float h : {-.5f,.5f})
                s.box(glass+glm::vec3(0,h,0),{.05f,.046f,1.1f},trim,false);
            for (float z : {-1.04f,0.f,1.04f})
                s.box(glass+glm::vec3(0,0,z),{.045f,.46f,.038f},trim,false);
        }
    }
    s.box({3.08f,mid,rear},{2.1f,half,.07f},siding);
    s.box({-.12f,eaves-.69f,rear},{1.09f,.69f,.07f},siding);
    s.box({2.f,eaves-.12f,front},{3.29f,.12f,.1f},trim);
    s.box({.98f,mid,rear-.025f},{.09f,half,.11f},trim);
    const glm::vec3 roofCentre(2.f,eaves,centre);
    if (!s.owns(roofCentre)) return;
    const auto roof=[&](MeshBuilder& m) {
        m.surface={Material::StandingSeam,{.29f,.32f,.34f}};
        if (s.mesh && s.lod<2) m.roofTrim=trim;
        m.gableRoof({-1.26f,rear-.23f},{5.26f,front+.23f},eaves,1.54f,false,.33f,&siding);
    };
    s.part(roofCentre,roof);
    if (s.collision) {
        std::vector<Vertex> triangles;
        MeshBuilder m(triangles);
        roof(m);
        for (const auto& v : triangles) s.collision->triangles.push_back(s.point(v.pos));
    }
}

// A shared solid deck for walking and rendering, with piles driven into
// the actual sea floor. On narrow decks leave the boarding side clear.
void landing(const Scene& s, const terrain::Island& land, const terrain::Landing& dock) {
    const float top=float(dock.deck), len=float(dock.length);
    if (dock.boathouse()) boathouse(s,land,dock);
    if (dock.concrete()) {
        concretePier(s,land,len,top);
        return;
    }
    const float width=.74f+.06f*float(dock.seed%4);
    const Surface planks{Material::FloorBoards,{.51f,.41f,.30f}};
    s.box({0,top-.10f,.5f*len},{width,.10f,.5f*len},planks);
    const int bays=int(std::ceil(len/3.3f));
    for (int i=0; i<=bays; ++i) {
        const float z=.35f+(len-.7f)*float(i)/bays;
        s.box({0,top-.27f,z},{width+.06f,.08f,.1f},kTimber,false);
        for (const float side : {-1.f,1.f}) {
            const float x=side*width;
            const float toe=float(land.ground(s.harbour.at(x,z)))-.6f;
            const float cap=top+((i==bays || (side<0 && i==bays-1)) ? .51f : -.06f);
            s.box({x,.5f*(cap+toe),z},{.085f,.5f*(cap-toe),.085f},kTimber,cap>top);
            if (s.lod==0 && cap>top)
                s.box({x,cap,z},{.091f,.035f,.091f},kBlack,false);
        }
    }
    if (s.lod==0) {
        for (int i=1; i<len/.24f; ++i)
            s.box({0,top+.001f,.24f*i},{width,.001f,.005f},kTimber,false);
        if (dock.boathouse()) return;
        // A ladder on the side opposite the berth.
        for (float z : {len-2.f,len-1.42f})
            s.box({-width-.09f,top-.56f,z},{.03f,1.05f,.03f},kFloat,false);
        for (int i=0;i<6;++i)
            s.box({-width-.09f,top-.26f*i,len-1.71f},{.04f,.025f,.30f},kFloat,false);
    }
}

void harbourScene(std::vector<Vertex>* mesh, CellColliders* collision, const town::Plan& plan,
                  grid::CellCoord cell, int lod) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    plan.island().islets().nearDocks(cell,[&](const terrain::Landing& dock) {
        const town::Harbour frame{town::HarbourKind::Marina,dock.pier,dock.out,1.,1.,dock.deck};
        landing({frame,cell,origin,lod,mesh,collision},plan.island(),dock);
    });
    for (const auto& h : plan.harbours()) {
        const glm::dvec2 rel = h.local(origin + grid::kCellSize * 0.5);
        if (std::abs(rel.x) > h.halfWidth + grid::kCellSize || std::abs(rel.y) > h.yardDepth + grid::kCellSize) continue;
        const Scene scene{h, cell, origin, lod, mesh, collision};
        if (h.cargo()) cargoTerminal(scene,plan.seed());
        else if (h.terminal()) terminal(scene, plan.seed());
        else marina(scene, plan.seed());
    }
}

}              

void addHarbours(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    harbourScene(&out, nullptr, plan, cell, lod);
}

void harbourColliders(CellColliders& out, const town::Plan& plan) {
    harbourScene(nullptr, &out, plan, out.cell, 0);
}

}                  
