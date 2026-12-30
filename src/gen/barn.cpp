                                                                                          
                                                                                              
                                                                  
#include "gen/building.hpp"
#include "gen/barn_fittings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace gen {
namespace {

constexpr float kOverhang = 0.35f;
constexpr float kKnee = 0.55f;                                                                 
constexpr float kLowerSlope = 1.8f;                                              
constexpr float kUpperSlope = 0.55f;                             

constexpr std::array<glm::vec3, 5> kWalls{{{0.55f, 0.14f, 0.11f}, {0.92f, 0.91f, 0.88f},
                                           {0.55f, 0.53f, 0.5f}, {0.25f, 0.22f, 0.2f},
                                           {0.55f, 0.62f, 0.52f}}};
constexpr std::array<glm::vec3, 4> kRoofTints{{{0.28f, 0.4f, 0.33f}, {0.32f, 0.32f, 0.34f},
                                               {0.4f, 0.14f, 0.12f}, {0.15f, 0.15f, 0.17f}}};

                                               
void orientedQuad(MeshBuilder& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d,
                  glm::vec2 ta, glm::vec2 tb, glm::vec2 tc, glm::vec2 td, glm::vec3 dir) {
    if (glm::dot(glm::cross(b - a, c - a), dir) >= 0.0f) m.quad(a, b, c, d, ta, tb, tc, td);
    else m.quad(a, d, c, b, ta, td, tc, tb);
}

                                                                                      
float roofRise(const BarnParams& p, float hw, float s) {
    const float run = hw + kOverhang;
    if (!p.gambrel) return hw * p.pitch * (1.0f - s / run);
    const float k = hw * kKnee, r1 = (run - k) * kLowerSlope;
    return s <= k ? r1 + (k - s) * kUpperSlope : (run - s) * kLowerSlope;
}

                                                                             
void gambrelRoof(MeshBuilder& m, const BarnParams& p, glm::vec3 c, glm::vec3 along, glm::vec3 across,
                 float halfLen, float hw, const Surface& gable) {
    const glm::vec3 up{0, 1, 0};
    const float run = hw + kOverhang, k = hw * kKnee;
    const glm::vec2 prof[5] = {{-run, 0}, {-k, roofRise(p, hw, k)}, {0, roofRise(p, hw, 0)},
                               {k, roofRise(p, hw, k)}, {run, 0}};
    auto P = [&](float a, glm::vec2 q) { return c + along * a + across * q.x + up * q.y; };
    float slope = 0.0f;
    for (int i = 0; i < 4; ++i) {
        const float len = glm::length(prof[i + 1] - prof[i]);
        const glm::vec3 dir = up + across * (prof[i].x + prof[i + 1].x < 0.0f ? -1.0f : 1.0f);
        orientedQuad(m, P(-halfLen, prof[i]), P(halfLen, prof[i]), P(halfLen, prof[i + 1]),
                     P(-halfLen, prof[i + 1]), {0, slope}, {2 * halfLen, slope},
                     {2 * halfLen, slope + len}, {0, slope + len}, dir);
        slope += len;
    }
    orientedQuad(m, P(-halfLen, prof[0]), P(halfLen, prof[0]), P(halfLen, prof[4]),
                 P(-halfLen, prof[4]), {0, 0}, {2 * halfLen, 0}, {2 * halfLen, 2 * run},
                 {0, 2 * run}, -up);
    const Surface roof = m.surface;
    m.surface = gable;
    for (const float a : {-halfLen, halfLen}) {
        const glm::vec3 dir = along * a;
        for (int i = 1; i < 4; ++i) {
            glm::vec3 t0 = P(a, prof[0]), t1 = P(a, prof[i]), t2 = P(a, prof[i + 1]);
            glm::vec2 u0 = prof[0], u1 = prof[i], u2 = prof[i + 1];
            if (glm::dot(glm::cross(t1 - t0, t2 - t0), dir) < 0.0f) std::swap(t1, t2), std::swap(u1, u2);
            m.tri(t0, t1, t2, u0, u1, u2);
        }
    }
    m.surface = roof;
}

                                                                   
void bracedPanel(MeshBuilder& m, const Frame& f, Rect r, const Surface& wall, const Surface& trim) {
    m.surface = wall;
    m.block(f, r, 0.0f, 0.08f);
    m.surface = trim;
    const float b = 0.14f, z0 = 0.08f, z1 = 0.11f;
    m.block(f, {r.min, {r.min.x + b, r.max.y}}, z0, z1);
    m.block(f, {{r.max.x - b, r.min.y}, r.max}, z0, z1);
    m.block(f, {{r.min.x + b, r.min.y}, {r.max.x - b, r.min.y + b}}, z0, z1);
    m.block(f, {{r.min.x + b, r.max.y - b}, {r.max.x - b, r.max.y}}, z0, z1);
    const Rect in = r.inset(b);
    for (const bool rising : {true, false}) {
        const glm::vec2 p0 = rising ? in.min : glm::vec2(in.min.x, in.max.y);
        const glm::vec2 p1 = rising ? in.max : glm::vec2(in.max.x, in.min.y);
        const glm::vec2 d = p1 - p0;
        Frame g;
        g.origin = f.at(p0.x, p0.y, 0.0f);
        g.right = glm::normalize(f.right * d.x + f.up * d.y);
        g.out = f.out;
        g.up = glm::cross(g.out, g.right);
        m.block(g, {{0, -b * 0.4f}, {glm::length(d), b * 0.4f}}, z0, rising ? z1 : z1 - 0.005f);
    }
}

}              

BarnParams randomBarn(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    BarnParams p;
    p.seed = seed;
    p.front = front;
    const float lotDepth = front == 0 || front == 2 ? lot.size().y : lot.size().x;
    const float width = r.uniform(9.0f, 13.0f), depth = std::min(r.uniform(12.0f, 19.0f), lotDepth - 3.0f);
    p.box = frontBox(lot, front, width, depth, r.uniform(1.5f, lotDepth - depth - 1.0f));
    p.eave = r.uniform(4.2f, 6.0f);
    p.gambrel = r.chance(0.6f);
    p.pitch = r.uniform(0.75f, 1.1f);
    const glm::vec3 wall = r.chance(0.5f) ? kWalls[0] : r.pick(kWalls);                    
    p.wall = {Material::Clapboard, wall};
    const bool light = wall.r > 0.8f;
    p.trim = {Material::TrimPaint, light ? glm::vec3(0.2f, 0.2f, 0.2f) : glm::vec3(0.93f)};
    p.roof = r.chance(0.7f) ? Surface{Material::StandingSeam, r.pick(kRoofTints)}
                            : Surface{Material::Shingles};
    p.sideWindows = r.range(1, 4);
    p.cupola = r.chance(0.4f);
    const auto form=rng::hash(seed,0xFAE0)%5;
    if (form==1 || form==2) {
        // Low, long steel machinery halls with sliding doors.
        p.pitch=form==1 ? .24f : .38f;
        p.gambrel=p.cupola=false;
        p.wall={Material::CorrugatedSteel,form==1 ? glm::vec3(.29f,.355f,.31f) : glm::vec3(.61f,.58f,.52f)};
        p.trim={Material::TrimPaint,{.22f,.24f,.235f}};
        p.roof={Material::StandingSeam,{.29f,.32f,.34f}};
        p.sideWindows=2;
    } else if (form==3) {
        p.gambrel=p.cupola=false;
        p.pitch=.62f;
        p.wall={Material::Clapboard,{.325f,.24f,.175f}};
        p.trim={Material::TrimPaint,{.205f,.154f,.111f}};
        p.roof={Material::StandingSeam,{.425f,.288f,.199f}};
    }
    return p;
}

void generateBarn(MeshBuilder& m, const BarnParams& p, int lod) {
    const auto first=m.size();
    const Footprint& b = p.box;
    const glm::vec2 c = b.centre(), size = b.size();
    const bool frontAlongX = p.front == 0 || p.front == 2;
    const float hw = (frontAlongX ? size.x : size.y) * 0.5f;                     
    const float halfLen = (frontAlongX ? size.y : size.x) * 0.5f;

    m.surface = {Material::Concrete, {0.65f, 0.64f, 0.6f}};               
    m.box({c.x, 0.15f, c.y}, {size.x * 0.5f + 0.04f, 0.15f, size.y * 0.5f + 0.04f}, kNoBottom);

                                              
    WindowSpec win = defaultWindow(WindowKind::Casement);
    win.width = 0.9f, win.height = 0.9f, win.sill = 0.4f, win.cols = 2, win.rows = 2;
    win.frameSurface = p.trim;
    win.trimSurface = p.trim;
    win.sillTrim = true;
    const auto walls = footprintWalls(b.min, b.max, 0.0f);
    const bool steel=p.wall.material==Material::CorrugatedSteel;
    const float doorW = std::min(steel ? 5.2f : 4.2f, hw * .8f), doorH = std::min(p.eave-.8f,steel ? 4.45f : 3.8f);
    for (int i = 0; i < 4; ++i) {
        const int face = (i - p.front + 4) % 4;
        const Wall& w = walls[std::size_t(i)];
        std::vector<float> xs;
        if (face == 1 || face == 3)
            for (int k = 0; k < p.sideWindows; ++k) xs.push_back(w.width * (float(k) + 0.5f) / float(p.sideWindows));
        else if (face == 2) xs.push_back(w.width * 0.5f);
        else if (w.width * 0.5f - doorW - 2.0f > 0.8f)
            xs = {w.width * 0.5f - doorW - 1.2f, w.width * 0.5f + doorW + 1.2f};
        std::vector<Opening> openings;
        for (const float x : xs)
            if (lod < 2)
                openings.push_back({{{x - 0.7f, 1.3f}, {x + 0.7f, 2.9f}}, win,
                                    windowId(rng::hash(p.seed, face, int(x * 10.0f)), Glass::Home)});
        wallWithOpenings(m, w, p.eave, openings, p.wall, lod);
        if (steel && lod<2) {
            m.surface={Material::Concrete,{.58f,.57f,.51f}};
            m.block(w.frame,{{0.f,.25f},{w.width,.92f}},.001f,.067f);
            m.surface=p.trim;
            m.block(w.frame,{{0.f,p.eave-.19f},{w.width,p.eave}},0,.16f);
        }
        if (face%2 && !lod) farm::louvresAndPosts(m,p,w,steel,lod);
        if (lod == 0) {                  
            m.surface = p.trim;
            m.block(w.frame, {{0, 0}, {0.18f, p.eave}}, 0.0f, 0.03f, kFront | kRight);
            m.block(w.frame, {{w.width - 0.18f, 0}, {w.width, p.eave}}, 0.0f, 0.03f, kFront | kLeft);
        }
    }

                                                 
    m.surface = p.roof;
    if (p.gambrel) {
        const glm::vec3 along = frontAlongX ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0);
        const glm::vec3 across = frontAlongX ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
        gambrelRoof(m, p, {c.x, p.eave, c.y}, along, across, halfLen, hw, p.wall);
    } else {
        if (lod == 0) m.roofTrim = p.trim;
        m.gableRoof(b.min, b.max, p.eave, hw * p.pitch, !frontAlongX, kOverhang, &p.wall);
        m.roofTrim.reset();
    }

                                                                    
    const Wall& fw = walls[std::size_t(p.front)];
    const Frame& f = fw.frame;
    const float mid = fw.width * 0.5f;
    if (lod == 2) {
        m.surface = {p.wall.material, p.wall.tint * 0.7f};
        m.face(f, {{mid - doorW * 0.5f, 0.05f}, {mid + doorW * 0.5f, doorH}}, 0.05f);
        return;
    }
    roofDrainage(m,b,p.eave,kOverhang,p.front,false,true,p.seed,lod);
    const auto& back=walls[(p.front+2)%4].frame;
    const float ridge=roofRise(p,hw,0);
    if (p.gambrel) {
        // Follow both pitches with a bargeboard on either gable.
        const float k=hw*kKnee;
        m.surface=p.trim;
        for (const auto& g:{f,back}) for (float sign:{-1.f,1.f}) {
            const auto corner=g.at(mid+sign*(hw+kOverhang),p.eave+.017f);
            const auto knee=g.at(mid+sign*k,p.eave+roofRise(p,hw,k)+.017f);
            const auto peak=g.at(mid,p.eave+ridge+.017f);
            m.beam(corner,knee,g.up*-.204f,g.out*.122f);
            m.beam(knee,peak,g.up*-.204f,g.out*.122f);
        }
    }
    const float sizeY=std::min(.891f,.332f*ridge);
    farm::louvres(m,back,mid,p.eave+.412f*ridge,steel ? 1.94f : 1.129f,sizeY,p.trim,lod);
    if (steel) {
        farm::louvres(m,f,mid,p.eave+.412f*ridge,1.94f,sizeY,p.trim,lod);
        for (float side:{-1.f,1.f}) {
            const float edge=mid+side*doorW*.25f;
            m.surface={Material::CorrugatedSteel,p.trim.tint*.73f};
            m.block(f,{{edge-doorW*.25f,.04f},{edge+doorW*.25f,doorH}},.08f,.165f);
            m.surface={Material::Aluminum,{.36f,.38f,.37f}};
            m.block(f,{{edge-.25f*doorW+.02f,doorH-.12f},{edge+.25f*doorW-.02f,doorH}},.165f,.215f);
            m.block(f,{{mid+side*.17f-.035f,1.f},{mid+side*.17f+.035f,1.56f}},.165f,.242f);
        }
    } else {
        bracedPanel(m, f, {{mid - doorW * 0.5f, 0.05f}, {mid, doorH}}, p.wall, p.trim);
        bracedPanel(m, f, {{mid, 0.05f}, {mid + doorW * 0.5f, doorH}}, p.wall, p.trim);
    }
    m.surface = {Material::Aluminum, {0.25f, 0.25f, 0.27f}};          
    m.block(f, {{mid - doorW - 0.2f, doorH + 0.05f}, {mid + doorW + 0.2f, doorH + 0.2f}}, 0.0f, 0.15f);
    farm::doorGear(m,f,p,mid,doorW,doorH,steel,lod);
    if (roofRise(p, hw, 0.95f) > 2.6f) {
        const float y = p.eave + 0.3f;
        bracedPanel(m, f, {{mid - 0.75f, y}, {mid + 0.75f, y + 1.7f}}, p.wall, p.trim);
        m.surface = p.roof;
        m.block(f, {{mid - 0.95f, y + 1.8f}, {mid + 0.95f, y + 2.0f}}, 0.0f, 0.8f);
        if (!lod) farm::pulley(m,f,mid,y+1.8f);
    }
    if (p.cupola) {                                                
        const float top = p.eave + roofRise(p, hw, 0.0f), s = 0.8f;
        m.surface = p.wall;
        m.box({c.x, top + 0.5f, c.y}, {s, 0.9f, s}, kNoBottom);
        m.surface = p.trim;
        m.trimBand(c - s, c + s, top + 1.3f, top + 1.45f, 0.08f);
        m.surface = p.roof;
        m.hipRoof(c - s - 0.1f, c + s + 0.1f, top + 1.45f, 1.0f);
        for (const auto& w:footprintWalls(c-s,c+s,top))
            farm::louvres(m,w.frame,s,.701f,1.021f,.816f,p.trim,lod);
        if (!lod) farm::vane(m,{c.x,top+2.446f,c.y},f);
    }
    if (!lod) porchSpill(m.vertices(),first,f.at(mid,doorH+.379f,.526f));
}

}                  
