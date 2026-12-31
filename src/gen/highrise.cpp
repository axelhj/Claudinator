                                                                                            
                                                                               
#include "gen/building.hpp"
#include "gen/exterior_detail.hpp"
#include "gen/interior.hpp"
#include "gen/office_roof.hpp"
#include "gen/tower_portico.hpp"
#include "gen/tower_crowns.hpp"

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

void crown(MeshBuilder& m, const HighRiseParams& p, const std::vector<HighRiseSection>& sections, float y, int lod) {
    const auto top = sections.back().box;
    const float small = std::min(top.size().x, top.size().y);
    if (p.crown == Crown::Pyramid) {
        m.surface = {Material::StandingSeam, {.45f, .62f, .55f}};
        m.hipRoof(top.min, top.max, y, std::min(p.crownHeight, small * .9f), .3f);
        return;
    }
    bool returning = false;
    const auto stair = towerStair(p, sections, returning);
    const Surface wall = p.tower.wall.material == Material::Glass ? kMetal : p.tower.wall;
    flatRoof(m, top, y, crownParapet(p.crown), wall, lod);
    if (lod < 2) drawEntry(m, stair, y, returning, lod);
    const auto plant = towerPlant(top, stair, y, p.crown);
    const Footprint base{{plant.min.x, plant.min.z}, {plant.max.x, plant.max.z}};
    const auto c = base.centre();
    if (p.crown == Crown::Stepped) {
        m.surface = wall;
        for (int i = 0; i < 3; ++i) {
            const float step = p.crownHeight / 3.f;
            const auto half = base.size() * (.5f - .11f * i);
            m.box({c.x, y + step * (i + .5f), c.y}, {half.x, step * .5f, half.y}, kNoBottom);
        }
        return;
    }
    plantBox(m, base, y, plant.max.y - y);
    if (lod == 0) {
        const float width = std::min(base.size().x * .39f, 2.25f);
        for (float side : {-1.f, 1.f}) {
            const float z = c.y + side * (base.size().y * .5f + .025f);
            m.surface = {Material::Aluminum, {.14f, .18f, .22f}};
            m.box({c.x, y + 2.23f, z}, {width, .97f, .04f});
            m.surface = kMetal;
            for (int i = 0; i < 12; ++i)
                m.box({c.x, y + 1.39f + .15f * i, z + side * .06f}, {width, .027f, .053f});
        }
    }
    const glm::vec3 at(c.x, plant.max.y, c.y);
    if (p.crown == Crown::Spire) {
        m.surface = kMetal;
        m.cone(at, std::min(base.size().x * .45f, small * .12f), p.crownHeight, segmentsFor(lod), false);
    } else if (p.crown == Crown::Mast) {
        m.surface = {Material::Aluminum, {.85f, .3f, .25f}};
        m.cylinder(at, .5f, p.crownHeight, std::max(segmentsFor(lod) / 2, 6), false);
        m.cone(at + glm::vec3(0, p.crownHeight, 0), .5f, 6.f, std::max(segmentsFor(lod) / 2, 6), false);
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

    const float grade = glm::clamp((narrow - 14.f) / 14.f, 0.f, 1.f);
    t.floorHeight += grade * .5f;
    t.groundHeight = 5.f + 2.f * grade;
    if (landmark && seed % 3 == 0) t.groundHeight = 8.f + .5f * (seed % 5);
    pf.groundHeight = t.groundHeight;
    pf.floorHeight = glm::max(pf.floorHeight, t.floorHeight);
    pf.ground.height = pf.doorSpec.height = t.doorSpec.height = t.groundHeight - .62f;
    for (auto* spec : {&t.a, &t.b, &pf.a, &pf.b})
        if (spec->kind != WindowKind::CurtainWall) {
            spec->glass = Glass::Office;
            spec->height += grade * .58f;
        }
    const float cu = r.uniform();
    p.crown = cu < 0.3f ? Crown::Flat : cu < 0.5f ? Crown::Spire : cu < 0.7f ? Crown::Pyramid
              : cu < 0.85f ? Crown::Stepped : Crown::Mast;
    p.crownHeight = r.uniform(5.0f, 16.0f);
    const auto rank = rng::hash(seed,0x71E5);
    const bool tall = narrow >= 20.f && rank % 100 < (narrow >= 40.f ? 14 : 36);
    if (!tall) {
        const int levels = 6 + int((rank >> 16) % 7);
        p.floors = levels - (p.podium ? pf.floors : 0);
        p.tiers = p.floors >= 7 && form == 1 ? 2 : 1;
        p.towerInset = std::min(p.towerInset, 1.3f);
        p.crown = form == 4 ? Crown::Stepped : Crown::Flat;
        p.crownHeight = 3.f;
    } else {
        p.towerInset = std::min(p.towerInset, (narrow - 20.f) * .5f);
        if (p.towerInset < .7f) p.podium = false, p.towerInset = 0.f;
        p.floors = std::clamp(p.floors, 16, int((narrow-2.f*p.towerInset)*1.5f));
    }
    towers::design(p);
    return p;
}

std::vector<HighRiseSection> highRiseSections(const HighRiseParams& p) {
    std::vector<HighRiseSection> sections;
    float y = 0.0f;
    int below = 0;                                                                         
    const auto design=towers::style(p);
    const bool classic=design==towers::Style::Classic;
    const float minimum=p.floors>=16 ? 20.f : kMinTower;
    Footprint tb = towers::basePlate(p);
    if (p.podium) {
        below = p.podiumFacade.floors;
        sections.push_back({tb, p.podiumFacade, y});
        y = facadeHeight(p.podiumFacade);
        tb = classic ? p.box.inset(p.towerInset) : towers::terrace(tb,design,0,minimum);
    }
                                                                                          
    int tiers = 1;
    for (Footprint f = tb.inset(p.setback); tiers < p.tiers && std::min(f.size().x, f.size().y) >= (p.floors >= 16 ? 20.f : kMinTower);
         f = f.inset(p.setback))
        ++tiers;
    if (!classic) tiers=towers::tiers(p,design,tb,minimum);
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
        f.groundHeight = street ? p.tower.groundHeight : f.floorHeight;
        f.groundOwn = f.door = street;
        f.seed = rng::hash(p.seed, 10 + i);
        f.detailFloors = std::max(0, p.tower.detailFloors - below);
        below += f.floors;
        sections.push_back({tb, f, y});
        y += facadeHeight(f);
        if (!classic) {
            tb=towers::terrace(tb,design,i+int(p.podium),minimum);
            continue;
        }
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
    const auto design=towers::style(p);
    for (std::size_t i = 0; i < sections.size(); ++i) {
        const auto& section = sections[i];
        auto& vertices=m.vertices();
        const auto start=vertices.size();
        // Past the first cell ring keep the relief and silhouette, but
        // use the repeating window material on elevated sections.
        const auto panes=i && design!=towers::Style::Classic && lod==1 ? 2 : lod;
        facadeAround(m, section.box, section.facade, p.front, panes, section.base);
        if (!i && lod < 2) {
            for (auto j=start;j+2<vertices.size();j+=3) {
                if (vertices[j].material!=std::uint32_t(Material::Glass) || !vertices[j].windowId) continue;
                if (std::max({vertices[j].pos.y,vertices[j+1].pos.y,vertices[j+2].pos.y})>
                    section.facade.groundHeight+.001f) continue;
                for (auto k=j;k<j+3;++k) {
                    if (!lod) vertices[k].material = std::uint32_t(Material::CarGlass);
                    vertices[k].windowId = 0x57000000u | (lod ? 0u : (p.seed & 0xffffffu));
                }
            }
        }
        if (!i && lod<2)
            lobbyPortal(m,footprintWalls(section.box.min,section.box.max,0)[p.front],section.facade,lod,design==towers::Style::Classic || lod>0);
        const float top = section.base + facadeHeight(section.facade);
        if (design!=towers::Style::Classic) {
            const auto walls=footprintWalls(section.box.min,section.box.max,section.base);
            if (!i && !lod) towers::portico(m,walls[p.front],section.facade,design);
            for (int face=0;face<4;++face)
                towers::embellish(m,walls[face],design,section.facade,lod,face);
            const auto draw=[&](const auto& wing) { towers::gallery(m,wing,section.facade,design,lod); };
            if (i) towers::wings(design,section,sections[i-1].box,draw);
            else towers::rear(design,section,p.front,draw);
            if (i+1==sections.size()) towers::roof(m,p,sections,top,lod,design);
            else flatRoof(m,section.box,top,.8f,section.facade.wall,lod,&sections[i+1].box);
            continue;
        }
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
        if (i + 1 == sections.size()) crown(m, p, sections, top, lod);
        else flatRoof(m, section.box, top, p.podium && i == 0 ? 0.9f : 0.6f,
                      section.facade.wall, lod, &sections[i + 1].box);
    }
}

}
