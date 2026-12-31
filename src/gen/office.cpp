#include "gen/building.hpp"
#include "gen/apartment_facade.hpp"
#include "gen/apartment_plan.hpp"
#include "gen/commercial_detail.hpp"
#include "gen/shopfront.hpp"
#include "gen/roof_plant.hpp"
#include "gen/parcel_house.hpp"
#include "gen/parcel_alley.hpp"
#include "gen/parcel_corner.hpp"
#include "gen/news.hpp"
#include "gen/police_station.hpp"
#include "gen/mediterranean.hpp"
#include "gen/stone_house.hpp"

#include <algorithm>
#include <array>

namespace gen {

OfficeParams randomOffice(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    OfficeParams p;
    p.seed = seed;
    p.front = front;
    p.box = lot.inset(r.uniform(1.0f, 3.0f));
                                        
    const bool deepAlongZ = front == 0 || front == 2;
    const float shrink = r.uniform(0.0f, 0.3f) * (deepAlongZ ? p.box.size().y : p.box.size().x);
    if (deepAlongZ) p.box.min.y += shrink * 0.5f, p.box.max.y -= shrink * 0.5f;
    else p.box.min.x += shrink * 0.5f, p.box.max.x -= shrink * 0.5f;


    const auto half = glm::min(lot.size() * .49f, glm::max(p.box.size() * .5f, glm::vec2(3.55f, 4.1f)));
    p.box = {lot.centre() - half, lot.centre() + half};
    const float u = r.uniform();
    p.style = u < 0.35f ? OfficeStyle::Curtain : u < 0.75f ? OfficeStyle::Ribbon : OfficeStyle::Punched;
    p.facade.floors = r.range(2, 5);
    p.facade.groundHeight = r.uniform(4.0f, 4.6f);
    p.facade.floorHeight = r.uniform(3.5f, 3.9f);
    p.parapet = r.uniform(0.6f, 1.4f);
    p.hvac = r.range(1, 4);
    p.canopy = r.chance(0.7f);
    styleOffice(r, p);
    const auto size = p.box.size();
    if (!p.shops && std::min(size.x, size.y) >= 18.f) {
        auto& f = p.facade;
        f.groundHeight += std::min(2.f, size.x * .06f);
        f.floorHeight += .35f;
        f.groundOwn = true;
        f.ground = defaultWindow(WindowKind::Storefront);
        f.ground.height = f.doorSpec.height = f.groundHeight - .65f;
        f.a.height += .32f;
        f.b.height += .32f;
    }
    if (!p.shops) {
        if (p.facade.ground.kind == WindowKind::Storefront) p.facade.ground.glass = Glass::Office;
        p.facade.doorSpec.glass = Glass::Office;
    }
    return p;
}

OfficeParams randomLoft(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    OfficeParams p;
    p.seed = seed;
    p.front = front;
    p.box = lot.inset(r.uniform(0.5f, 1.5f));
    p.style = OfficeStyle::Loft;
    p.facade.floors = r.range(3, 5);
    p.facade.groundHeight = r.uniform(4.2f, 4.8f);
    p.facade.floorHeight = r.uniform(3.6f, 4.0f);
    p.parapet = r.uniform(0.8f, 1.4f);
    p.hvac = r.range(0, 1);
    p.canopy = false;
    p.waterTank = r.chance(0.6f);
    styleOffice(r, p);
    return p;
}

void styleOffice(Rng& r, OfficeParams& p) {
    static constexpr std::array<Surface, 4> kPanels{{{Material::Concrete, {0.9f, 0.88f, 0.84f}},
                                                     {Material::Aluminum, {0.7f, 0.72f, 0.74f}},
                                                     {Material::Brick, {0.8f, 0.75f, 0.7f}},
                                                     {Material::Concrete, {0.7f, 0.68f, 0.64f}}}};
    FacadeSpec& f = p.facade;
    f.seed = p.seed;
    f.door = true;
    f.doorSpec = defaultWindow(WindowKind::Storefront);
    f.doorSpec.door = true;
    f.rhythm = 0;
    f.rhythmLength = 1;
    f.topOwn = false;
    f.swapEvery = 0;
    switch (p.style) {
        case OfficeStyle::Curtain:
            f.a = f.b = randomWindow(r, WindowKind::CurtainWall);
            f.bay = r.uniform(1.5f, 2.2f);
            f.corner = 0.0f;
            f.wall = f.groundWall = {Material::Glass, f.a.glassTint * 0.5f};                   
            f.groundOwn = true;
            f.ground = f.a;
            f.ground.sill = 0.0f;                            
            break;
        case OfficeStyle::Ribbon:
            f.a = f.b = randomWindow(r, WindowKind::Ribbon);
            f.bay = r.uniform(2.8f, 3.6f);
            f.corner = r.chance(0.5f) ? 0.0f : r.uniform(0.6f, 1.5f);
            f.wall = r.pick(kPanels);
            f.groundWall = r.chance(0.5f) ? f.wall : Surface{Material::Concrete, {0.5f, 0.5f, 0.5f}};
            f.groundOwn = r.chance(0.6f);
            f.ground = defaultWindow(WindowKind::Storefront);
            break;
        case OfficeStyle::Punched:
            f.a = randomWindow(r, r.chance(0.5f) ? WindowKind::Punched : WindowKind::Casement);
            f.a.glass = Glass::Office;
            f.a.width *= 1.3f, f.a.height = 1.9f, f.a.sill = 0.8f;
            f.b = f.a;
            f.b.width *= 0.6f;
            randomRhythm(r, f);
            f.bay = r.uniform(2.2f, 3.0f);
            f.corner = r.uniform(0.6f, 1.2f);
            f.wall = r.pick(kPanels);
            f.groundWall = {Material::Concrete, {0.55f, 0.55f, 0.53f}};
            f.groundOwn = true;
            f.ground = defaultWindow(WindowKind::Storefront);
            f.swapEvery = r.chance(0.3f) ? 2 : 0;
            break;
        case OfficeStyle::Loft: {
            static constexpr std::array<glm::vec3, 4> kBricks{{{0.75f, 0.42f, 0.32f},
                                                               {0.6f, 0.38f, 0.3f},
                                                               {0.85f, 0.7f, 0.55f},
                                                               {0.55f, 0.45f, 0.4f}}};
            const bool arched = r.chance(0.5f);
            f.a = randomWindow(r, arched ? WindowKind::Arched : WindowKind::Casement);
            f.a.width = r.uniform(1.5f, 1.9f), f.a.height = std::min(r.uniform(2.2f, 2.6f), f.floorHeight - 1.2f);
            f.a.sill = 0.8f;
            f.a.lintel = f.a.sillTrim = true;
            f.a.shutters = false;
            f.a.frameSurface = {Material::TrimPaint, r.chance(0.5f) ? glm::vec3(0.15f, 0.2f, 0.17f) : glm::vec3(0.1f)};
            f.b = f.a;
            f.bay = r.uniform(2.6f, 3.2f);
            f.corner = r.uniform(0.7f, 1.1f);
            f.wall = f.groundWall = {Material::Brick, r.pick(kBricks)};


            const auto finish = rng::hash(p.seed,0xF1A7)%8;
            if (finish<4) {
                constexpr glm::vec3 plaster[] = {{.92f,.84f,.67f},{.88f,.87f,.82f},
                                                {.56f,.62f,.65f},{.65f,.68f,.57f}};
                f.wall = {Material::TrimPaint,plaster[finish]};
                if (finish%2) f.groundWall = {Material::Concrete,{.44f,.42f,.39f}};
            }
            f.groundOwn = true;
            f.ground = defaultWindow(WindowKind::Storefront);
            f.topOwn = arched && r.chance(0.5f);
            f.top = randomWindow(r, WindowKind::Arched);
            f.top.width = f.a.width * 0.8f, f.top.height = std::min(1.8f, f.floorHeight - 1.3f);
            break;
        }
    }
                                                                                    
    const bool glazed = f.groundOwn && f.ground.kind == WindowKind::Storefront;
    p.shops = glazed && Rng(rng::hash(p.seed, 0x5809)).chance(p.style == OfficeStyle::Loft ? 0.85f : 0.5f);
}

void generateOffice(MeshBuilder& m, const OfficeParams& p, int lod) {
    if (policeFacility(p.facility)) return station::draw(m,p,lod);
    if (p.facility != Facility::None) return drawFacility(m,p,lod);
    if (p.stone != StoneHouse::None) return stone::draw(m,p,lod);
    const FacadeSpec& f = p.facade;
    const float H = facadeHeight(f);
    const auto walls=parcel::walls(p.box,p.outline,0);
    for (int i=0;i<walls.count;++i) {
        const auto& wall=walls[i];
        const int face=(i+walls.count-p.front)%walls.count;
        if (parcel::service(p.outline,face)) {
            auto rear=f;
            rear.ground=parcel::servicePane(p.outline);
            rear.groundWall=p.seed%3 ? Surface{Material::Brick,{.81f,.647f,.591f}}
                                      : Surface{Material::Concrete,{.583f,.548f,.477f}};
            if (p.outline.curved()) {
                rear.groundWall={Material::Brick,f.wall.tint*.819f};
                rear.frenchBalconies=rear.windowGardens=false;
            }
            rear.wall.tint*=.866f;
            buildFacade(m,wall,rear,face,lod);
            parcel::alley::rear(m,wall,p,lod,face);
        } else if (p.shops && parcel::returnShop(p.outline,face)) {
            auto shop=f;
            shop.door=false;
            shop.seed=rng::hash(p.seed,0xF361,face);
            buildFacade(m,wall,shop,0,lod);
            if (lod<2) shopfront(m,wall,shop,shop.seed,lod);
        } else buildFacade(m,wall,f,face,lod);
    }
    const Surface parapetWall = p.style == OfficeStyle::Curtain
                                    ? Surface{Material::Aluminum, {0.7f, 0.72f, 0.74f}}
                                    : f.wall;
    const auto variant = rng::hash(p.seed,0xC055)%4;
    if (lod < 2 && p.style != OfficeStyle::Loft) {
        m.surface = {Material::Aluminum,variant == 1 ? glm::vec3(.23f,.27f,.3f) : glm::vec3(.81f,.77f,.68f)};
        if (variant == 0 || variant == 1)
            for (float y = f.groundHeight; y < H-.5f; y += f.floorHeight)
                m.trimBand(p.box.min,p.box.max,y-.16f,y+.06f,variant ? .27f : .45f);
        if (variant == 2)
            for (const auto& w : footprintWalls(p.box.min,p.box.max,0)) {
                const auto bays = repeatAlong(w.width-2.f*f.corner,f.bay);
                for (int i = 1; i < bays.count; i += 2) {
                    const float x = f.corner+i*bays.step;
                    m.block(w.frame,{{x-.08f,f.groundHeight},{x+.08f,H+.24f}},.01f,.43f);
                }
            }
    }
    const bool access = accessibleRoof(p);
    const auto core=parcel::core(p.box,p.outline);
    const auto stairs=p.apartments ? apartments::Core(p.box,p.seed).stairs :
                                    stairFootprint(core,false,p.seed,f.groundHeight);
    if (p.outline.angular()) parcel::roof(m,p,H,lod);
    else rooftop::deck(m,p,stairs,H,parapetWall,lod);
    if (p.apartments) apartments::dress(m,p,lod);
    else if (p.style == OfficeStyle::Loft) commercial::loftFront(m,p,lod);
    if (p.outline.angular()) parcel::corner(m,walls,p,lod);

    if (access && lod<2) {
        rooftop::stairHouse(m,p,stairs,H,lod);
        if (!p.outline.angular() || core.size().x>=8.5f)
            rooftop::layout(core,stairs,H,p.seed,p.waterTank,f.frenchBalconies,
                        [&](rooftop::Fixture kind,LocalBox b) {
            const auto c=(b.max+b.min)*.5f;
            switch (kind) {
                case rooftop::Fixture::Tank: return rooftop::tank(m,{c.x,H,c.z},lod);
                case rooftop::Fixture::AirHandler: return rooftop::airHandler(m,b,p.seed,lod);
                case rooftop::Fixture::Collector: return rooftop::collectors(m,b,lod);
                case rooftop::Fixture::FlowerBed: return rooftop::garden(m,b,p.seed,lod);
                case rooftop::Fixture::Shade: {
                    auto terrace=p;
                    terrace.box={{b.min.x,b.min.z},{b.max.x,b.max.z}};
                    return mediterraneanRoof(m,terrace,H,lod);
                }
                case rooftop::Fixture::ShadePost: return; // Built together with the cloth.
            }
        });
    } else if (!access && !p.outline.angular()) mediterraneanRoof(m, p, H, lod);
    if (lod >= 2) return;
    const auto& front=walls[p.front];
    if (p.shops) shopfront(m,front,f,p.seed,lod);
    else {
        lobbyPortal(m,front,f,lod,!p.canopy);
        if (p.canopy) commercial::canopy(m,front,f,lod);
    }
}

}                  
