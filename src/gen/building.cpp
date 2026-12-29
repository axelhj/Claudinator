#include "gen/building.hpp"
#include "gen/house_finish.hpp"
#include "gen/exterior_detail.hpp"
#include "gen/mediterranean.hpp"

#include <array>
#include <cmath>

namespace gen {
namespace {

constexpr std::array<const char*, kBuildingTypes> kNames{"office", "highrise", "victorian",
                                                         "barn", "warehouse", "shed", "civic", "loft", "villa", "flex"};

                                                                                         
void ring(MeshBuilder& m, const Footprint& f, float y0, float y1, float t, float out) {
    const glm::vec2 lo = f.min - out, hi = f.max + out;
    const float cy = (y0 + y1) * 0.5f, hy = (y1 - y0) * 0.5f, w = t + out;
    const float cx = (lo.x + hi.x) * 0.5f, hx = (hi.x - lo.x) * 0.5f;
    const float cz = (lo.y + hi.y) * 0.5f, hz = (hi.y - lo.y) * 0.5f - w;
    m.box({cx, cy, lo.y + w * 0.5f}, {hx, hy, w * 0.5f}, kNoBottom);
    m.box({cx, cy, hi.y - w * 0.5f}, {hx, hy, w * 0.5f}, kNoBottom);
    m.box({lo.x + w * 0.5f, cy, cz}, {w * 0.5f, hy, hz}, kNoBottom);
    m.box({hi.x - w * 0.5f, cy, cz}, {w * 0.5f, hy, hz}, kNoBottom);
}

}              

const char* buildingTypeName(BuildingType t) { return kNames[static_cast<std::size_t>(t)]; }

glm::vec3 turnFront(glm::vec3 v, int front) {
    switch (front) {
        case 1: return {v.z, v.y, -v.x};
        case 2: return {-v.x, v.y, -v.z};
        case 3: return {-v.z, v.y, v.x};
        default: return v;
    }
}

void placeFrom(MeshBuilder& m, std::size_t first, glm::vec2 centre, int front) {
    const glm::vec3 c(centre.x, 0.0f, centre.y);
    for (std::size_t i = first; i < m.size(); ++i) {
        Vertex& v = m.vertices()[i];
        v.pos = turnFront(v.pos, front) + c;
        v.normal = turnFront(v.normal, front);
    }
}

Footprint frontBox(Footprint lot, int front, float width, float depth, float setback) {
    const glm::vec2 c = lot.centre();
    switch (front) {
        case 0: return {{c.x - width * 0.5f, lot.max.y - setback - depth}, {c.x + width * 0.5f, lot.max.y - setback}};
        case 1: return {{lot.max.x - setback - depth, c.y - width * 0.5f}, {lot.max.x - setback, c.y + width * 0.5f}};
        case 2: return {{c.x - width * 0.5f, lot.min.y + setback}, {c.x + width * 0.5f, lot.min.y + setback + depth}};
        default: return {{lot.min.x + setback, c.y - width * 0.5f}, {lot.min.x + setback + depth, c.y + width * 0.5f}};
    }
}

void facadeAround(MeshBuilder& m, const Footprint& f, const FacadeSpec& s, int front, int lod,
                  float y) {
    const auto walls = footprintWalls(f.min, f.max, y);
    for (int i = 0; i < 4; ++i) buildFacade(m, walls[std::size_t(i)], s, (i - front + 4) % 4, lod);
}

void wallWithOpenings(MeshBuilder& m, const Wall& w, float height,
                      const std::vector<Opening>& openings, const Surface& wall, int lod) {
    const Frame& f = w.frame;
    m.surface = wall;
    if (lod >= 1) {
        m.face(f, {{0, 0}, {w.width, height}});
        for (const Opening& o : openings) addWindowModule(m, f, o.cell, o.spec, wall, o.id, lod);
        return;
    }
    float x = 0.0f;
    for (const Opening& o : openings) {
        m.surface = wall;
        m.face(f, {{x, 0}, {o.cell.min.x, height}});                                        
        m.face(f, {{o.cell.min.x, 0}, {o.cell.max.x, o.cell.min.y}});             
        m.face(f, {{o.cell.min.x, o.cell.max.y}, {o.cell.max.x, height}});          
        addWindowModule(m, f, o.cell, o.spec, wall, o.id, lod);
        x = o.cell.max.x;
    }
    m.surface = wall;
    m.face(f, {{x, 0}, {w.width, height}});
}

void flatRoof(MeshBuilder& m, const Footprint& f, float y, float parapet, const Surface& wall,
              int lod, const Footprint* opening) {
    const Surface roof{Material::Concrete, {0.6f, 0.6f, 0.58f}};
    if (lod >= 2) {                     
        m.surface = wall;
        for (const Wall& w : footprintWalls(f.min, f.max, y)) m.face(w.frame, {{0, 0}, {w.width, parapet}});
        // The coarse terrace still surrounds the next tower tier. A
        // solid cap here would extend into the exposed room above it.
        y += parapet;
    }
    m.surface = roof;
    const auto deck = [&](float x0, float z0, float x1, float z1) {
        m.quad({(x0+x1)*.5f,y,(z0+z1)*.5f}, {0,0,(z1-z0)*.5f}, {(x1-x0)*.5f,0,0});
    };
    // Only the next solid tower tier is a permanent cutout. The active
    // interior opens its own stairwell when the real stairs are available.
    if (opening) {
        deck(f.min.x,f.min.y,opening->min.x,f.max.y);
        deck(opening->max.x,f.min.y,f.max.x,f.max.y);
        deck(opening->min.x,f.min.y,opening->max.x,opening->min.y);
        deck(opening->min.x,opening->max.y,opening->max.x,f.max.y);
    } else deck(f.min.x,f.min.y,f.max.x,f.max.y);
    if (lod>=2) return;
    m.surface = wall;
    ring(m, f, y, y + parapet, 0.3f, 0.0f);
    m.surface = {Material::Concrete, {0.85f, 0.85f, 0.82f}};           
    ring(m, f, y + parapet, y + parapet + 0.08f, 0.3f, 0.05f);
}

void hvacUnit(MeshBuilder& m, glm::vec2 c, glm::vec2 half, float y, int lod) {
    const float h = 1.4f;
    m.surface = {Material::Aluminum, {0.75f, 0.76f, 0.75f}};
    m.box({c.x, y + h * 0.5f, c.y}, {half.x, h * 0.5f, half.y}, kNoBottom);
    if (lod > 0) return;
    m.surface = {Material::Aluminum, {0.2f, 0.2f, 0.21f}};
    const float r = std::min(half.x, half.y) * 0.6f;
    m.cylinder({c.x, y + h, c.y}, r, 0.25f, 12, true);
}


static void ensureWindowWidth(FacadeSpec& f) {
    for (auto* w : {&f.a, &f.b, &f.ground, &f.top}) {
        if (w->door) continue;
        w->width = std::max(w->width, 1.62f);
    }
}

BuildingParams randomBuilding(BuildingType type, std::uint64_t seed, Footprint lot, int front, bool mediterranean,bool avenue) {
    Rng r(seed);
    BuildingParams p;
    p.type = type;
    switch (type) {
        case BuildingType::Victorian: p.victorian = randomVictorian(r, lot, front, seed); break;
        case BuildingType::Warehouse: p.warehouse = randomWarehouse(r, lot, front, seed); break;
        case BuildingType::Barn: p.barn = randomBarn(r, lot, front, seed); break;
        case BuildingType::HighRise: p.highRise = randomHighRise(r, lot, front, seed); break;
        case BuildingType::Shed: p.shed = randomShed(r, lot, front, seed); break;
        case BuildingType::Civic: p.civic = randomCivic(r, lot, front, seed); break;
        case BuildingType::Loft: p.office = randomLoft(r, lot, front, seed); break;
        case BuildingType::Villa: p.villa = randomVilla(r, lot, front, seed); break;
        case BuildingType::Flex: p.flex = randomFlex(r, lot, front, seed); break;
        default: p.type = BuildingType::Office, p.office = randomOffice(r, lot, front, seed); break;
    }
    switch (type) {
        case BuildingType::Victorian:
            ensureWindowWidth(p.victorian.facade);
            houseFinish(p.victorian.facade,p.victorian.roofSurface,seed);
            if (seed%4==0) p.victorian.pitch*=.63f;
            break;
        case BuildingType::Villa:
            ensureWindowWidth(p.villa.facade);
            if (!p.villa.grand && p.villa.pitch>0.f) houseFinish(p.villa.facade,p.villa.roof,seed);
            break;
        case BuildingType::HighRise:
            ensureWindowWidth(p.highRise.podiumFacade);
            ensureWindowWidth(p.highRise.tower);
            break;
        case BuildingType::Loft:
        case BuildingType::Office: ensureWindowWidth(p.office.facade); break;
        default: break;
    }
    if (mediterranean) mediterraneanFinish(p,lot,r,avenue);
    return p;
}

Footprint footprintOf(const BuildingParams& p) {
    switch (p.type) {
        case BuildingType::Victorian: return victorianFootprint(p.victorian);
        case BuildingType::Warehouse: {
            Footprint f = p.warehouse.hall;
            if (p.warehouse.annex.size().x > 0.0f)
                f = {glm::min(f.min, p.warehouse.annex.min), glm::max(f.max, p.warehouse.annex.max)};
            return f;
        }
        case BuildingType::Barn: return p.barn.box;
        case BuildingType::HighRise: return p.highRise.box;
        case BuildingType::Shed: return p.shed.box;
        case BuildingType::Civic: return civicFootprint(p.civic);
        case BuildingType::Villa: return villaFootprint(p.villa);
        case BuildingType::Flex: return p.flex.box;
        default: return p.office.box;
    }
}

static void exteriorFinish(std::vector<Vertex>& vertices,std::size_t start,BuildingType type,
                           std::uint64_t seed,int lod) {
    const auto h=rng::hash(seed,0x7EA4);
    const auto condition=buildingCondition(type,seed);
    const bool worn=condition!=Condition::Maintained;
    const auto wear=condition==Condition::Neglected ? 246u : 145u;
    const float saturation=.68f+float((h>>16)%19)*.01f;
    const float exposure=worn ? .96f-float(wear)*.00031f : .96f;
    const bool panels=type==BuildingType::HighRise || type==BuildingType::Office;
    for (auto k=start;k<vertices.size();++k) {
        auto& v=vertices[k];
        if (v.material<std::uint32_t(Material::Concrete) || v.material>std::uint32_t(Material::StandingSeam)) continue;
        const float value=glm::dot(v.color,glm::vec3(.26f,.64f,.10f));
        // Ground bounce and sheltered undersides. Keep a consistent tone on
        // distant walls, including their painted window regions.
        const float shelter=v.normal.y<-.6f ? .71f : v.pos.y<.14f ? .87f : 1.f;
        v.color=glm::mix(glm::vec3(value),v.color,saturation)*(exposure*shelter);
        if (v.windowId || lod>=2) continue;
        const bool panel=panels && v.material==unsigned(Material::Concrete) && std::abs(v.normal.y)<.2f;
        if (worn || panel)
            v.windowId=0x59000000u | (std::uint32_t(h)&0x7fff00u) | (panel ? 0x800000u : 0u) | (worn ? wear : 0u);
    }
}

static void residentialDetails(MeshBuilder& m,const BuildingParams& p,int lod,std::size_t first) {
    if (lod>=2) return;
    if (p.type==BuildingType::Villa) {
        const auto& v=p.villa;
        if (v.pitch>0.f)
            roofDrainage(m,v.box,facadeHeight(v.facade),.5f,v.front,v.hip,v.cottage,v.seed,lod);
        porchLight(m,footprintWalls(v.box.min,v.box.max,0)[v.front],v.facade,lod,first,
                   buildingCondition(p.type,v.seed)==Condition::Maintained);
    } else if (p.type==BuildingType::Victorian) {
        const auto& v=p.victorian;
        roofDrainage(m,v.box,.5f+facadeHeight(v.facade),.4f,v.front,v.roof==VictorianRoof::Hip,
                     v.roof==VictorianRoof::FrontGable,v.seed,lod);
        porchLight(m,footprintWalls(v.box.min,v.box.max,.5f)[v.front],v.facade,lod,first,
                   buildingCondition(p.type,v.seed)==Condition::Maintained);
    }
}

// Ground-floor glass goes through the alpha pass only in the detailed
// mesh, where the wall has real openings. Keep the facade's exact window
// metadata for shading whenever a different building is being previewed.
static void streetGlass(std::vector<Vertex>& v,std::size_t first,const BuildingParams& p) {
    float top;
    switch (p.type) {
        case BuildingType::Office:
        case BuildingType::Loft: top=p.office.facade.groundHeight; break;
        case BuildingType::Victorian: top=.5f+p.victorian.facade.groundHeight; break;
        case BuildingType::Civic: top=p.civic.plinth+p.civic.facade.groundHeight; break;
        case BuildingType::Barn: top=p.barn.eave; break;
        case BuildingType::Shed: top=p.shed.eave; break;
        case BuildingType::Villa: top=p.villa.facade.groundHeight; break;
        case BuildingType::Warehouse: top=p.warehouse.annexFacade.groundHeight; break;
        case BuildingType::Flex: top=p.flex.office.groundHeight; break;
        default: return; // Towers already tag their lobby panes.
    }
    for (auto i=first;i+2<v.size();i+=3) {
        if (v[i].material!=unsigned(Material::Glass) || !v[i].windowId) continue;
        if (std::max({v[i].pos.y,v[i+1].pos.y,v[i+2].pos.y})>top+.001f) continue;
        for (auto k=i;k<i+3;++k) v[k].material=unsigned(Material::CarGlass);
    }
}

void generateBuilding(MeshBuilder& m, const BuildingParams& p, int lod) {
    const auto first=m.vertices().size();
    switch (p.type) {
        case BuildingType::Victorian: generateVictorian(m, p.victorian, lod); break;
        case BuildingType::Warehouse: generateWarehouse(m, p.warehouse, lod); break;
        case BuildingType::Barn: generateBarn(m, p.barn, lod); break;
        case BuildingType::HighRise: generateHighRise(m, p.highRise, lod); break;
        case BuildingType::Shed: generateShed(m, p.shed, lod); break;
        case BuildingType::Civic: generateCivic(m, p.civic, lod); break;
        case BuildingType::Loft: generateOffice(m, p.office, lod); break;
        case BuildingType::Villa: generateVilla(m, p.villa, lod); break;
        case BuildingType::Flex: generateFlex(m, p.flex, lod); break;
        default: generateOffice(m, p.office, lod); break;
    }
    if (!lod) streetGlass(m.vertices(),first,p);
    residentialDetails(m,p,lod,first);
    const auto seed=[&]() {
        switch (p.type) {
            case BuildingType::Villa: return p.villa.seed;
            case BuildingType::Victorian: return p.victorian.seed;
            case BuildingType::Barn: return p.barn.seed;
            case BuildingType::Shed: return p.shed.seed;
            case BuildingType::Warehouse: return p.warehouse.seed;
            case BuildingType::Flex: return p.flex.seed;
            case BuildingType::HighRise: return p.highRise.seed;
            case BuildingType::Civic: return p.civic.seed;
            default: return p.office.seed;
        }
    };
    exteriorFinish(m.vertices(),first,p.type,seed(),lod);
}

void generateBuilding(MeshBuilder& m, BuildingType type, std::uint64_t seed, Footprint lot,
                      int front, int lod) {
    generateBuilding(m, randomBuilding(type, seed, lot, front), lod);
}

}                  
