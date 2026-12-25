                                                                                            
                                                                               
#include "gen/building.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {
namespace {

constexpr float kMinTower = 13.0f;

const Surface kPlant{Material::CorrugatedSteel, {0.75f, 0.76f, 0.78f}};
const Surface kMetal{Material::Aluminum, {0.8f, 0.82f, 0.85f}};

int segmentsFor(int lod) { return lod == 0 ? 16 : lod == 1 ? 10 : 6; }

void plantBox(MeshBuilder& m, const Footprint& f, float y, float h) {
    m.surface = kPlant;
    const glm::vec2 c = f.centre(), half = f.size() * 0.5f;
    m.box({c.x, y + h * 0.5f, c.y}, {half.x, h * 0.5f, half.y}, kNoBottom);
}

void crown(MeshBuilder& m, const HighRiseParams& p, Footprint top, float y, int lod) {
    const glm::vec2 c = top.centre(), size = top.size();
    const float small = std::min(size.x, size.y);
                                                                                        
    const Surface wall = p.tower.wall.material == Material::Glass ? kMetal : p.tower.wall;
    switch (p.crown) {
        case Crown::Flat:
            flatRoof(m, top, y, 1.5f, wall, lod);
            plantBox(m, top.inset(small * 0.22f), y, 5.0f);
            break;
        case Crown::Spire:
            flatRoof(m, top, y, 1.0f, wall, lod);
            plantBox(m, top.inset(small * 0.3f), y, 4.0f);
            m.surface = kMetal;
            m.cone({c.x, y + 4.0f, c.y}, small * 0.12f, p.crownHeight, segmentsFor(lod), false);
            break;
        case Crown::Pyramid:
            m.surface = {Material::StandingSeam, {0.45f, 0.62f, 0.55f}};                     
            m.hipRoof(top.min, top.max, y, std::min(p.crownHeight, small * 0.9f), 0.3f);
            break;
        case Crown::Stepped: {                                              
            Footprint f = top;
            float h = y;
            m.surface = wall;
            for (int i = 0; i < 3 && std::min(f.size().x, f.size().y) > 4.0f; ++i) {
                const float step = p.crownHeight / 3.0f;
                m.box({f.centre().x, h + step * 0.5f, f.centre().y},
                      {f.size().x * 0.5f, step * 0.5f, f.size().y * 0.5f}, kNoBottom);
                h += step;
                f = f.inset(small * 0.12f);
            }
            break;
        }
        case Crown::Mast:
            flatRoof(m, top, y, 1.2f, wall, lod);
            plantBox(m, top.inset(small * 0.25f), y, 4.5f);
            m.surface = {Material::Aluminum, {0.85f, 0.3f, 0.25f}};
            m.cylinder({c.x, y + 4.5f, c.y}, 0.5f, p.crownHeight, std::max(segmentsFor(lod) / 2, 6), false);
            m.cone({c.x, y + 4.5f + p.crownHeight, c.y}, 0.5f, 6.0f, std::max(segmentsFor(lod) / 2, 6), false);
            break;
    }
}

}              

HighRiseParams randomHighRise(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    static constexpr std::array<Surface, 4> kPodium{{{Material::Brick},
                                                     {Material::Concrete, {0.92f, 0.88f, 0.8f}},
                                                     {Material::Brick, {0.7f, 0.6f, 0.55f}},
                                                     {Material::Concrete, {0.6f, 0.6f, 0.6f}}}};
    HighRiseParams p;
    p.seed = seed;
    p.front = front;
    p.box = lot.inset(r.uniform(.48f, .93f));
    p.podium = r.chance(0.65f);
    p.towerInset = p.podium ? r.uniform(1.5f, 3.0f) : 0.0f;
    const float narrow = std::min(p.box.size().x,p.box.size().y);
    p.towerInset = std::min(p.towerInset,std::max(0.f,(narrow-kMinTower)*.5f));
    if (p.towerInset < .7f) p.podium = false, p.towerInset = 0.f;
    p.floors = r.range(12, 27);
    const auto form = rng::hash(p.seed,0xA110)%6;
    if (form == 0 && narrow > 18.f) p.floors += narrow > 23.f ? 39 : 24;
    if (form == 3 && narrow > 20.f) p.floors += 19;
    if (form == 5 && narrow > 17.f) p.floors += 8;
    const bool landmark = narrow>=32.f && narrow<96.f;
    if (landmark) {
        p.podium=true;
        p.towerInset=narrow*.14f;
        p.floors+=22;
    }
    p.tiers = r.range(1, 3);
    if (landmark || form == 1 || form == 2) p.tiers = 3;
    p.setback = r.uniform(1.15f, 2.45f);

    if (landmark) p.setback=std::max(p.setback,narrow*.075f);
    FacadeSpec& pf = p.podiumFacade;
    pf.floors = r.range(2, 4);
    pf.groundHeight = 5.0f;
    pf.floorHeight = 4.0f;
    pf.a = pf.b = randomWindow(r, r.chance(0.5f) ? WindowKind::Arched : WindowKind::Punched);
    pf.bay = r.uniform(3.0f, 4.0f);
    pf.corner = r.uniform(0.8f, 1.5f);
    pf.wall = pf.groundWall = r.pick(kPodium);
    pf.groundOwn = pf.door = true;
    pf.ground = pf.doorSpec = defaultWindow(WindowKind::Storefront);
    pf.doorSpec.door = true;
    pf.seed = rng::hash(seed, 1);

    FacadeSpec& t = p.tower;
    t.floorHeight = r.uniform(3.6f, 4.0f);
    t.detailFloors = 8;                                                               
    const float u = r.uniform();
    if (u < 0.55f) {
        t.a = t.b = randomWindow(r, WindowKind::CurtainWall);
        t.bay = r.uniform(1.5f, 2.0f);
        t.wall = t.groundWall = {Material::Glass, t.a.glassTint * 0.45f};
    } else if (u < 0.75f) {
        t.a = t.b = randomWindow(r, WindowKind::Ribbon);
        t.bay = 3.0f;
        t.wall = t.groundWall = r.pick(kPodium);
    } else {
        t.a = t.b = randomWindow(r, WindowKind::Punched);
        t.bay = r.uniform(2.0f, 2.6f);
        t.corner = r.uniform(0.8f, 1.6f);
        t.wall = t.groundWall = r.pick(kPodium);
        t.detailFloors = 4;
    }
                                                                           
    t.ground = defaultWindow(WindowKind::CurtainWall);
    t.ground.sill = 0.0f;
    t.doorSpec = defaultWindow(WindowKind::Storefront);
    t.doorSpec.door = true;

    const float cu = r.uniform();
    p.crown = cu < 0.3f ? Crown::Flat : cu < 0.5f ? Crown::Spire : cu < 0.7f ? Crown::Pyramid
              : cu < 0.85f ? Crown::Stepped : Crown::Mast;
    p.crownHeight = r.uniform(5.0f, 16.0f);
    return p;
}

std::vector<HighRiseSection> highRiseSections(const HighRiseParams& p) {
    std::vector<HighRiseSection> sections;
    float y = 0.0f;
    int below = 0;                                                                         
    Footprint tb = p.box;
    if (p.podium) {
        below = p.podiumFacade.floors;
        sections.push_back({p.box, p.podiumFacade, y});
        y = facadeHeight(p.podiumFacade);
        tb = p.box.inset(p.towerInset);
    }
                                                                                          
    int tiers = 1;
    for (Footprint f = tb.inset(p.setback); tiers < p.tiers && std::min(f.size().x, f.size().y) >= kMinTower;
         f = f.inset(p.setback))
        ++tiers;
    static constexpr float kShare[3] = {0.6f, 0.25f, 0.15f};
    float total = 0.0f;
    for (int i = 0; i < tiers; ++i) total += kShare[i];
    int left = p.floors;
    for (int i = 0; i < tiers; ++i) {
        const bool last = i == tiers - 1;
        FacadeSpec f = p.tower;
        const int want = std::max(1, int(std::lround(float(p.floors) * kShare[i] / total)));
        f.floors = last ? left : std::min(want, left - (tiers - 1 - i));
        left -= f.floors;
        const bool street = !p.podium && i == 0;
        f.groundHeight = street ? 5.0f : f.floorHeight;
        f.groundOwn = f.door = street;
        f.seed = rng::hash(p.seed, 10 + i);
        f.detailFloors = std::max(0, p.tower.detailFloors - below);
        below += f.floors;
        sections.push_back({tb, f, y});
        y += facadeHeight(f);
        tb = tb.inset(p.setback);
        const auto style = rng::hash(p.seed,0xA110)%6;
        if (style == 1 || style == 2) {
            const glm::vec2 shift = style == 1 ? glm::vec2(.65f,0) : glm::vec2(-.5f,.5f);
            tb.min += p.setback*shift;
            tb.max += p.setback*shift;
        }
    }
    return sections;
}

void generateHighRise(MeshBuilder& m, const HighRiseParams& p, int lod) {
    const auto sections = highRiseSections(p);
    for (std::size_t i = 0; i < sections.size(); ++i) {
        const auto& section = sections[i];
        facadeAround(m, section.box, section.facade, p.front, lod, section.base);
        const float top = section.base + facadeHeight(section.facade);
        if (lod < 2 && rng::hash(p.seed,0xA110)%3 == 0) {
            m.surface = {Material::Aluminum,{.48f,.5f,.55f}};
            const auto& box = section.box;
            for (float x : {box.min.x,box.max.x}) for (float z : {box.min.y,box.max.y})
                m.box({x,(section.base+top)*.5f,z},{.185f,(top-section.base)*.5f,.185f},kNoBottom);
            for (float y = section.base+section.facade.groundHeight; y < top-.5f; y += 4*section.facade.floorHeight)
                m.trimBand(box.min,box.max,y-.24f,y,.28f);
        }
        const auto form = rng::hash(p.seed,0xA110)%6;
        if (form==4 && lod<2 && (!p.podium || i)) {
            // Alternating corner balconies with inset metal balustrades.
            const auto& f = section.facade;
            for (const Wall& wall : footprintWalls(section.box.min,section.box.max,section.base)) {
                for (int j=1; j<f.floors; ++j) {
                    const float h=f.groundHeight+(j-1)*f.floorHeight;
                    const float start = (j/3)%2 ? .6f : wall.width*.57f;
                    const float stop = start + wall.width*.37f;
                    m.surface = {Material::TrimPaint,{.63f,.59f,.51f}};
                    if (lod == 1) {
                        m.face(wall.frame, {{start,h-.18f},{stop,h}}, 1.05f);
                        m.surface = {Material::Aluminum,{.18f,.22f,.26f}};
                        m.face(wall.frame, {{start,h},{stop,h+.95f}}, 1.04f);
                        continue;
                    }
                    m.block(wall.frame,{{start,h-.18f},{stop,h}},.01f,1.05f);
                    m.surface = {Material::Aluminum,{.18f,.22f,.26f}};
                    m.block(wall.frame,{{start,h},{stop,h+.95f}},.95f,1.04f);
                    for (float x : {start,stop-.08f}) m.block(wall.frame,{{x,h},{x+.08f,h+.95f}},.02f,.95f);
                }
            }
        } else if (p.seed%4==2 || p.seed%4==3) {
            const auto& box=section.box;
            m.surface={Material::Aluminum,p.seed%2 ? glm::vec3(.87f,.52f,.23f) : glm::vec3(.12f,.25f,.34f)};
            for (const Wall& wall : footprintWalls(box.min,box.max,section.base)) {
                const auto& f=section.facade;
                const auto bays=repeatAlong(wall.width-2.f*f.corner,f.bay);
                for (int j=0; j<=bays.count; j+=2) {
                    const float x=f.corner+j*bays.step;
                    if (lod > 0) m.face(wall.frame, {{x-.119f,.08f},{x+.119f,top-section.base}}, .45f);
                    else m.block(wall.frame,{{x-.119f,.08f},{x+.119f,top-section.base}},0,.45f);
                }
            }
        }
        if (i + 1 == sections.size()) crown(m, p, section.box, top, lod);
        else flatRoof(m, section.box, top, p.podium && i == 0 ? 0.9f : 0.6f,
                      section.facade.wall, lod, &sections[i + 1].box);
    }
}

} // namespace gen
