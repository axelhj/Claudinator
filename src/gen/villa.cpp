                                                                                            
                                                                                               
                                                                                             
                                                                                      
#include "gen/building.hpp"

#include <algorithm>
#include <array>

namespace gen {
namespace {

constexpr float kGarageHeight = 2.48f, kOverhang = 0.5f;

float garageRise(const VillaParams& p) {
    // Keep the entire roof below the eaves on a single-storey house.
    return p.facade.floors == 1 ? .24f : std::min(.84f, .20f * p.garageWidth);
}
constexpr std::array<glm::vec3, 7> kPaints{{{0.86f, 0.82f, 0.72f},
                                            {0.78f, 0.8f, 0.74f},
                                            {0.76f, 0.8f, 0.84f},
                                            {0.9f, 0.88f, 0.8f},
                                            {0.88f, 0.85f, 0.7f},
                                            {0.92f, 0.92f, 0.9f},
                                            {0.72f, 0.7f, 0.66f}}};
constexpr std::array<glm::vec3, 4> kDoors{{{0.45f, 0.15f, 0.12f}, {0.15f, 0.2f, 0.35f}, {0.18f, 0.3f, 0.2f}, {0.9f, 0.9f, 0.88f}}};

struct Size {
    float w, d;
};
Size houseSize(const VillaParams& p) {
    const bool alongX = p.front == 0 || p.front == 2;
    return {alongX ? p.box.size().x : p.box.size().y, alongX ? p.box.size().y : p.box.size().x};
}

                                                                       
float porchSpan(float half, float centre) {
    return std::min(half - std::abs(centre) - .85f, 8.6f);
}
constexpr float kPorchPost = 2.17f;
constexpr std::array<float, 3> kPostSpacing{.29f, .61f, .96f};

struct Garage {
    float x0, x1, z0, z1;
};
Garage garageOf(const VillaParams& p) {
    const Size s = houseSize(p);
    const float zf = s.d * 0.5f - p.garageSet;
    const float a = s.w * 0.5f, b = s.w * 0.5f + p.garageWidth;
    return p.garageSide > 0 ? Garage{a, b, zf - p.garageDepth, zf} : Garage{-b, -a, zf - p.garageDepth, zf};
}

LocalBox placed(const VillaParams& p, glm::vec3 lo, glm::vec3 hi) {
    const glm::vec3 c(p.box.centre().x, 0.0f, p.box.centre().y);
    const glm::vec3 a = turnFront(lo, p.front) + c, b = turnFront(hi, p.front) + c;
    return {glm::min(a, b), glm::max(a, b)};
}

}              

VillaParams randomVilla(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    VillaParams p;
    p.seed = seed;
    p.front = front;
    FacadeSpec& f = p.facade;
    f.seed = seed;
    f.floors = r.chance(0.6f) ? 1 : 2;
    const auto style = rng::hash(seed,0x510E)%5;
    if (style == 0) f.floors = 1;
    if (style == 1) f.floors = 2;
    float w = f.floors == 1 ? r.uniform(10.0f, 13.5f) : r.uniform(8.5f, 11.0f);
    float d = r.uniform(8.5f, 10.5f);
    const bool alongX = front == 0 || front == 2;
    const float lotW = alongX ? lot.size().x : lot.size().y, lotD = alongX ? lot.size().y : lot.size().x;
    if (style == 0) w = std::min(w+3.1f,16.3f);
    if (style == 1) w -= 1.1f;
    w = std::min(w,std::max(6.f,lotW-1.1f));
    p.garageWidth = r.chance(0.65f) ? (r.chance(0.6f) ? r.uniform(5.6f, 6.4f) : r.uniform(3.4f, 3.8f)) : 0.0f;
    if (lotW>=34.f && lotD>=34.f) {
        Rng estate(rng::hash(seed,0xE57A));
        w=std::min(lotW-10.f,estate.uniform(20.5f,27.5f));
        d=estate.uniform(15.5f,20.f);
        f.floors=style==0 ? 1 : 2;
        p.garageWidth=estate.uniform(5.8f,6.6f);
    } else if (w+p.garageWidth>std::min(lotW-3.f,20.8f)) p.garageWidth=0.f;
    p.garageDepth = r.uniform(6.2f, 7.0f);
    p.garageSet = r.uniform(0.4f, 1.4f);
    if (style == 2 && lotD > 18.f) p.garageSet = -.68f;
    p.garageSide = r.chance(0.5f) ? 1 : -1;
    const float setback = std::min(r.uniform(5.0f, 9.0f), std::max(lotD - d - 8.0f, 1.0f));
    const Footprint all = frontBox(lot, front, w + p.garageWidth, d, setback);
    const glm::vec3 shift = turnFront({-float(p.garageSide) * p.garageWidth * 0.5f, 0.0f, 0.0f}, front);
    const glm::vec2 c = all.centre() + glm::vec2(shift.x, shift.z);
    const glm::vec2 half = alongX ? glm::vec2(w, d) * 0.5f : glm::vec2(d, w) * 0.5f;
    p.box = {c - half, c + half};

    f.groundHeight = 2.9f;
    f.floorHeight = 2.8f;
    f.bay = r.uniform(2.8f, 3.4f);
    f.corner = 0.3f;
    f.wall = {Material::Clapboard, r.pick(kPaints)};
    f.groundWall = f.floors == 2 && r.chance(0.3f) ? Surface{Material::Brick, {0.8f, 0.68f, 0.6f}} : f.wall;
    f.a = randomWindow(r, r.chance(0.5f) ? WindowKind::Punched : WindowKind::Sash);
    f.a.sill = 0.9f;
    f.a.height = std::min(f.a.height, 1.5f);
    f.a.lintel = false;
    f.a.sillTrim = r.chance(0.5f);
    f.a.shutters = r.chance(0.25f);
    f.b = f.a;
    f.rhythm = 0;
    f.rhythmLength = 1;
    f.symmetric = true;
    f.door = true;
    f.doorSpec = defaultDoor();
    f.doorSpec.frameSurface = {Material::TrimPaint, r.pick(kDoors)};
    p.hip = r.chance(0.5f);
    p.pitch = r.uniform(0.32f, 0.5f);
    p.roof = r.chance(0.7f) ? Surface{Material::Shingles, glm::vec3(r.uniform(0.45f, 0.75f))}
                            : Surface{Material::Shingles, {0.6f, 0.45f, 0.35f}};
    p.chimney = r.chance(0.4f);
    if (style == 0) {
        p.pitch = .23f;
        p.hip = true;
        f.groundWall = f.wall = {Material::Brick,{.77f,.55f,.42f}};
    } else if (style == 3) {
        p.pitch = 0;
        f.groundWall = {Material::Concrete,{.8f,.77f,.7f}};
        f.wall = {Material::TrimPaint,{.32f,.36f,.38f}};
        f.a.shutters = f.b.shutters = false;
        p.chimney = false;
    } else if (style == 1) {
        p.hip = false;
        p.roof = {Material::StandingSeam,{.29f,.37f,.4f}};
    }
    return p;
}

void generateVilla(MeshBuilder& m, const VillaParams& p, int lod) {
    const std::size_t first = m.size();
    const Size s = houseSize(p);
    const FacadeSpec& f = p.facade;
    const float H = facadeHeight(f), hw = s.w * 0.5f, hd = s.d * 0.5f;
    const Footprint house{{-hw, -hd}, {hw, hd}};
    facadeAround(m, house, f, 0, lod);
    const Surface trim{Material::TrimPaint, {0.93f, 0.92f, 0.88f}};
    if (lod == 0) {                                                     
        m.surface = trim;
        for (const Wall& w : footprintWalls(house.min, house.max, 0.0f)) {
            m.block(w.frame, {{0, 0}, {0.16f, H}}, 0.0f, 0.03f, kFront | kRight);
            m.block(w.frame, {{w.width - 0.16f, 0}, {w.width, H}}, 0.0f, 0.03f, kFront | kLeft);
        }
        m.roofTrim = trim;
    }
    m.surface = p.roof;
    const float rise = p.pitch * ((p.hip ? std::min(hw, hd) : hd) + kOverhang);
    if (p.pitch == 0) {
        flatRoof(m,house,H,.36f,trim,lod);
        if (lod < 2) {
            m.surface = {Material::Aluminum,{.18f,.22f,.24f}};
            m.trimBand(house.min,house.max,H-.16f,H,.28f);
            if (f.floors > 1) m.trimBand(house.min,house.max,f.groundHeight-.1f,f.groundHeight,.23f);
        }
    } else if (p.hip) m.hipRoof(house.min, house.max, H, rise, kOverhang);
    else m.gableRoof(house.min, house.max, H, rise, true, kOverhang, &f.wall);
    if (p.garageWidth <= 0.0f) m.roofTrim.reset();

    if (p.garageWidth > 0.0f) {
        const Garage g = garageOf(p);
        const float gx = (g.x0 + g.x1) * 0.5f, gz = (g.z0 + g.z1) * 0.5f;
        m.surface = f.wall;
        m.box({gx, kGarageHeight * 0.5f, gz}, {(g.x1 - g.x0) * 0.5f, kGarageHeight * 0.5f, (g.z1 - g.z0) * 0.5f},
              kNoBottom & ~kTop & ~(p.garageSide > 0 ? kLeft : kRight));
        m.surface = p.roof;
        m.gableRoof({g.x0, g.z0}, {g.x1, g.z1}, kGarageHeight, garageRise(p), false, 0.f, &f.wall);
        m.roofTrim.reset();
        if (lod < 2) {                                             
            const Frame fr{{g.x0, 0.0f, g.z1}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            const float gw = g.x1 - g.x0, dw = gw > 5.0f ? gw - 1.0f : gw - 0.8f, x0 = (gw - dw) * 0.5f;
            m.surface = {Material::TrimPaint, {0.93f, 0.93f, 0.9f}};
            m.block(fr, {{x0, 0.0f}, {x0 + dw, 2.2f}}, 0.0f, 0.04f);
            if (lod == 0) {
                m.surface = {Material::TrimPaint, {0.6f, 0.6f, 0.58f}};
                for (int k = 1; k < 4; ++k) m.face(fr, {{x0 + 0.05f, 0.55f * float(k) - 0.02f}, {x0 + dw - 0.05f, 0.55f * float(k) + 0.02f}}, 0.045f);
            }
        }
    }
    if (p.chimney) {                                                     
        const float x = -float(p.garageSide) * (hw - 0.7f);
        m.surface = {Material::Brick, {0.7f, 0.45f, 0.38f}};
        m.box({x, (H - 0.5f + H + rise + 0.9f) * 0.5f, -hd * 0.3f}, {0.45f, (rise + 1.4f) * 0.5f, 0.35f}, kNoBottom);
    }
    if (lod < 2) {                                                       
        const Repeat rep = repeatAlong(s.w - 2.0f * f.corner, f.bay);
        const float x = -hw + f.corner + rep.centre(rep.count / 2);
        m.surface = {Material::Concrete, {0.75f, 0.74f, 0.72f}};
        m.box({x, 0.08f, hd + 0.45f}, {0.9f, 0.08f, 0.45f}, kNoBottom);
        const auto style = rng::hash(p.seed,0x510E)%5;
        if (s.w>20.f) {
            // A broad colonnade spans the ground floor of the largest homes.
            const float span=porchSpan(hw,x);
            m.surface=trim;
            m.box({x,2.65f,hd+1.23f},{span,.13f,1.24f});
            for (float end : {-1.f,1.f}) for (float u : kPostSpacing) {
                const float px=x+end*span*u;
                m.box({px,1.26f,hd+kPorchPost},{.12f,1.26f,.12f},kNoBottom);
                m.box({px,.23f,hd+kPorchPost},{.19f,.23f,.19f},kNoBottom);
            }
        } else if (style != 2) {
            const float span = std::min(hw-std::abs(x)-.15f,style == 0 ? 3.4f : 1.55f);
            m.surface = trim;
            m.box({x,2.52f,hd+.54f},{span,.089f,.58f});
            if (style == 1) {
                m.surface = p.roof;
                m.gableRoof({x-span,hd},{x+span,hd+1.04f},2.61f,.72f,false,.08f,&f.wall);
            }
            if (style != 3 && span > 1.f) {
                m.surface = trim;
                for (float end : {-1.f,1.f})
                    m.box({x+end*(span-.11f),1.23f,hd+.81f},{.073f,1.23f,.073f},kNoBottom);
            }
        }
    }
    placeFrom(m, first, p.box.centre(), p.front);
}

Footprint villaFootprint(const VillaParams& p) {
    Footprint f = p.box;
    for (const LocalBox& b : villaBoxes(p)) f = {glm::min(f.min, glm::vec2(b.min.x, b.min.z)), glm::max(f.max, glm::vec2(b.max.x, b.max.z))};
    return f;
}

std::vector<LocalBox> villaBoxes(const VillaParams& p) {
    if (p.garageWidth <= 0.0f) return {};
    const Garage g = garageOf(p);
    std::vector<LocalBox> boxes{placed(p, {g.x0, 0.0f, g.z0}, {g.x1, kGarageHeight + garageRise(p), g.z1})};
    const auto size = houseSize(p);
    if (size.w > 20.f) {
        const auto& f = p.facade;
        const auto rep = repeatAlong(size.w - 2.f*f.corner, f.bay);
        const float x = -.5f*size.w + f.corner + rep.centre(rep.count/2);
        const float span = porchSpan(.5f*size.w,x);
        const float z = .5f*size.d + kPorchPost;
        for (float end : {-1.f,1.f}) for (float u : kPostSpacing) {
            const float px=x+end*span*u;
            boxes.push_back(placed(p,{px-.19f,0.f,z-.19f},{px+.19f,2.52f,z+.19f}));
        }
    }
    return boxes;
}

}                  
