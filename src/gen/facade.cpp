#include "gen/facade.hpp"
#include "gen/house_finish.hpp"
#include "gen/shopfront.hpp"
#include "gen/historic_merchant.hpp"
#include "gen/building_condition.hpp"
#include "gen/mediterranean.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

float storeyY(const FacadeSpec& s, int floor) {
    return floor == 0 ? 0.0f : s.groundHeight + float(floor - 1) * s.floorHeight;
}

unsigned quantize(float v, float scale, unsigned max) {
    return std::min(unsigned(std::lround(std::max(v, 0.0f) * scale)), max);
}

                                                                                            
                                                                    
void paintedRegion(MeshBuilder& m, const Frame& f, Rect r, const Surface& s, std::uint32_t id,
                   glm::vec2 count) {
    if (r.w() <= 0.0f || r.h() <= 0.0f) return;

    const glm::vec2 uv = count;
    m.surface = s;
    m.windowId = id;
    m.quad(f.at(r.min.x, r.min.y), f.at(r.max.x, r.min.y), f.at(r.max.x, r.max.y),
           f.at(r.min.x, r.max.y), {0, 0}, {uv.x, 0}, uv, {0, uv.y});
    m.windowId = 0;
}

                                                                                        
                                                                                             
                                                                                       
void stripFloor(MeshBuilder& m, const Frame& f, Rect band, const WindowSpec& a,
                const Surface& wall, int panes, std::uint32_t id, int lod) {
    const Rect o = openingIn(band, a);
    const float d = a.depth, zg = lod >= 1 ? 0.02f : -d + 0.03f;
    m.surface = {Material::Glass, a.glassTint};
    m.windowId = id | kWindowStrip;
    m.quad(f.at(o.min.x, o.min.y, zg), f.at(o.max.x, o.min.y, zg), f.at(o.max.x, o.max.y, zg),
           f.at(o.min.x, o.max.y, zg), {0, 0}, {float(panes), 0}, {float(panes), 1}, {0, 1});
    m.windowId = 0;
    if (lod >= 1) return;
    m.surface = wall;
    m.face(f, {band.min, {band.max.x, o.min.y}});
    m.face(f, {{band.min.x, o.max.y}, band.max});
    const float x0 = o.min.x, x1 = o.max.x, lo = o.min.y, hi = o.max.y, L = x1 - x0;
    m.quad(f.at(x0, lo, 0), f.at(x1, lo, 0), f.at(x1, lo, -d), f.at(x0, lo, -d), {0, 0}, {L, 0},
           {L, d}, {0, d});                          
    m.quad(f.at(x1, hi, 0), f.at(x0, hi, 0), f.at(x0, hi, -d), f.at(x1, hi, -d), {0, 0}, {L, 0},
           {L, d}, {0, d});                            
    m.surface = a.frameSurface;
    const float fw = a.frame, zf = -d + 0.07f;
    m.block(f, {{x0, lo}, {x1, lo + fw}}, -d, zf);
    if (a.kind == WindowKind::Ribbon) {
        m.block(f, {{x0, hi - fw}, {x1, hi}}, -d, zf);
        for (int i = 1; i < panes; ++i) {
            const float x = x0 + L * float(i) / float(panes);
            m.block(f, {{x - fw * 0.5f, lo + fw}, {x + fw * 0.5f, hi - fw}}, -d, zf);
        }
    }
}

}              

float facadeHeight(const FacadeSpec& s) {
    return s.groundHeight + float(s.floors - 1) * s.floorHeight;
}

void randomRhythm(Rng& r, FacadeSpec& s) {
    s.rhythmLength = r.range(1, 5);
    s.rhythm = r.below(1u << s.rhythmLength) & ~1u;                      
    s.symmetric = r.chance(0.7f);
}

std::string rhythmString(const FacadeSpec& s) {
    std::string out;
    for (int i = 0; i < s.rhythmLength; ++i) out += (s.rhythm >> i) & 1u ? 'B' : 'A';
    return out;
}

const WindowSpec& windowAt(const FacadeSpec& s, int floor, int bay, int bays, bool front) {
    if (floor == 0) {
        if (front && s.door && bay == bays / 2) return s.doorSpec;
        if (front && shopBay(s.street,bay,bays)) {
            static const auto window=defaultWindow(WindowKind::Storefront);
            static const auto door=[] {
                auto p=defaultWindow(WindowKind::Storefront);
                p.door=true;
                p.sill=.03f;
                return p;
            }();
            return shopDoor(s.street,bay,bays) ? door : window;
        }
        if (s.groundOwn) return s.ground;
    }
    if (s.topOwn && floor > 0 && floor == s.floors - 1) return s.top;
    const int i = s.symmetric ? std::min(bay, bays - 1 - bay) : bay;
    bool useB = (s.rhythm >> (i % std::max(s.rhythmLength, 1))) & 1u;
    if (s.swapEvery > 0 && floor > 0 && floor % s.swapEvery == 0) useB = !useB;
    return useB ? s.b : s.a;
}

                                                                                 
                                                                          
                                                                                            
std::uint32_t paintedFacadeId(float bay, float floorHeight, const WindowSpec& w,
                              unsigned variant) {
    const Rect o = openingIn({{0, 0}, {bay, floorHeight}}, w);
    const auto tone = [](float channel) { return quantize(channel - .5f, 6, 3); };
    const auto tint = tone(w.glassTint.r) | tone(w.glassTint.g) << 2 | tone(w.glassTint.b) << 4;
    return 0x80000000u | (std::uint32_t(w.glass) & 3u) << 29 | tint << 22 |
           quantize(o.w() / bay, 31, 31) << 17 | quantize(o.h() / floorHeight, 31, 31) << 12 |
           quantize(o.min.y / floorHeight, 15, 15) << 8 | (variant & 255u);
}



static unsigned circuit(const FacadeSpec& s, int floor) {
    return (unsigned(rng::hash(s.seed, 0xC17)) + 73u * unsigned(floor)) & 255u;
}

static std::uint32_t paneId(const FacadeSpec& s, int face, int floor, int bay, Glass glass) {
    return (windowId(rng::hash(s.seed, face, floor, bay), glass) & ~0x0FF00000u) | (circuit(s, floor) << 20);
}

// Even a glazed building has a masonry service wall across a narrow
// passage. Shallow vents stay within the apron of either foundation.
static void serviceWall(MeshBuilder& m,const Wall& wall,const FacadeSpec& s,int face,int lod) {
    const auto& frame=wall.frame;
    const float w=wall.width,h=facadeHeight(s);
    const auto seed=rng::hash(s.seed,face,0xA117);
    const bool warm=(seed%3)!=0;
    const auto masonry=[&](Surface finish,float tone) {
        if (finish.material==Material::Glass || finish.material==Material::Aluminum)
            finish=warm ? Surface{Material::Brick,{.88f,.92f,.89f}}
                        : Surface{Material::Concrete,{.76f,.75f,.72f}};
        finish.tint*=tone;
        return finish;
    };
    m.surface=masonry(s.groundWall,.81f);
    m.face(frame,{{0,0},{w,s.groundHeight}});
    if (h>s.groundHeight) {
        m.surface=masonry(s.wall,.93f);
        m.face(frame,{{0,s.groundHeight},{w,h}});
    }
    if (lod>=2 || w<3.) return;
    m.surface={Material::Concrete,{.47f,.456f,.422f}};
    m.block(frame,{{.01f,.025f},{w-.01f,.36f}},0,.034f,kNoBack);
    if (lod) return;
    const auto run=repeatAlong(w,10.f);
    const float tray=s.groundHeight-.29f;
    // Keep service pipes below seven centimetres deep. The smallest
    // permitted gap still leaves space for the matching wall opposite.
    for (int i=0;i<run.count;++i) {
        const float pipe=run.centre(i)+((seed&1) ? -.18f : .18f)*run.step;
        const float l=pipe-.052f,r=pipe+.052f;
        m.surface={Material::Aluminum,(seed&2) ? glm::vec3(.2f,.21f,.206f) : glm::vec3(.39f,.27f,.194f)};
        m.block(frame,{{l,.078f},{r,h-.12f}},0,.058f,kFront|kLeft|kRight);
        m.block(frame,{{l-.018f,.06f},{r+.018f,.20f}},0,.068f,kNoBack);
        m.surface={Material::Aluminum,{.494f,.47f,.436f}};
        for (float y=.51f;y<h-.24f;y+=std::max(1.6f,.5f*s.floorHeight))
            m.block(frame,{{pipe-.108f,y},{pipe+.108f,y+.046f}},0,.07f,kNoBack);
    }
    m.surface={Material::Aluminum,{.275f,.28f,.258f}};
    m.block(frame,{{.15f,tray-.04f},{w-.15f,tray+.06f}},0,.035f,kNoBack);
    const float x=w*.5f;
    m.surface={Material::Aluminum,{.132f,.129f,.115f}};
    m.block(frame,{{x-.362f,.58f},{x+.362f,1.08f}},0,.017f,kNoBack);
    m.surface={Material::Aluminum,{.39f,.394f,.378f}};
    for (float y=.62f;y<1.064f;y+=.074f)
        m.block(frame,{{x-.326f,y},{x+.326f,y+.029f}},.016f,.047f,kFront|kTop|kBottom);
}

void buildFacade(MeshBuilder& m, const Wall& wall, const FacadeSpec& s, int face, int lod) {
    if (face>0 && (s.alleyWalls & (1u<<face))) return serviceWall(m,wall,s,face,lod);
    const Frame& f = wall.frame;
    const float w = wall.width, H = facadeHeight(s), gh = s.groundHeight;
    const float c = std::min(s.corner, w * 0.25f);
    const Repeat rep = repeatAlong(w - 2.0f * c, s.bay);
    const bool front = face == 0;
    const bool tended = buildingCondition(BuildingType::Villa,s.seed)!=Condition::Neglected;

                                              
    const bool continuous = lod >= 2 && s.groundWall.material == s.wall.material && s.groundWall.tint == s.wall.tint;
    if (!continuous) {
        m.surface = s.groundWall;
        m.face(f, {{0, 0}, {c, gh}});
        m.face(f, {{w - c, 0}, {w, gh}});
    }
    const float start = continuous ? 0.f : gh;
    m.surface = s.wall;
    m.face(f, {{0, start}, {c, H}});
    m.face(f, {{w - c, start}, {w, H}});

    if (lod >= 2) {
        const WindowSpec& g = windowAt(s, 0, 0, rep.count, false);
        paintedRegion(m, f, {{c, 0}, {w - c, gh}}, s.groundWall,
                      paintedFacadeId(rep.step, gh, g, circuit(s, 0)), {float(rep.count), 1.0f});
        const auto upper = s.a.kind == WindowKind::Ribbon && s.b.kind == s.a.kind && !s.topOwn
            ? repeatAlong(w - 2.f*c, 1.4f) : rep;
        paintedRegion(m, f, {{c, gh}, {w - c, H}}, s.wall,
                      paintedFacadeId(upper.step, s.floorHeight, s.a, circuit(s, 1)),
                      {float(upper.count), float(s.floors - 1)});
        return;
    }
    if (lod == 1) {                                                 
        m.surface = s.groundWall;
        m.face(f, {{c, 0}, {w - c, gh}});
        m.surface = s.wall;
        m.face(f, {{c, gh}, {w - c, H}});
    }
                                                                                      
    const bool strips = s.a.kind == s.b.kind && !s.topOwn &&
                        (s.a.kind == WindowKind::CurtainWall || s.a.kind == WindowKind::Ribbon);
                                                                                            
    const int detail = std::min(s.detailFloors, s.floors);
    auto stores = shopRng(s.seed);
    int end = 0;
    std::uint32_t name = 0;
    if (lod == 0 && detail < s.floors) {
        m.surface = s.wall;
        m.face(f, {{c, storeyY(s, detail)}, {w - c, H}});
    }
    for (int floor = 0; floor < s.floors; ++floor) {
        const float y0 = storeyY(s, floor), y1 = floor == 0 ? gh : y0 + s.floorHeight;
        const Surface& wallS = floor == 0 ? s.groundWall : s.wall;
        if (strips && floor > 0) {
            const int panes = s.a.kind == WindowKind::Ribbon ? repeatAlong(w - 2.0f * c, 1.4f).count
                                                             : rep.count;
            stripFloor(m, f, {{c, y0}, {w - c, y1}}, s.a, wallS, panes,
                       paneId(s, face, floor, 999, s.a.glass),
                       floor >= detail ? std::max(lod, 1) : lod);
            continue;
        }
        const int modLod = floor >= detail ? std::max(lod, 1) : lod;
        for (int i = 0; i < rep.count; ++i) {
            const Rect cell{{c + rep.step * float(i), y0}, {c + rep.step * float(i + 1), y1}};
            const WindowSpec& spec = windowAt(s, floor, i, rep.count, front);
            auto id = paneId(s, face, floor, i, spec.glass);
            if (front && floor == 0 && s.groundOwn && s.ground.glass == Glass::Shop &&
                !stone::historic::shopFacade(s)) {
                if (i == end) {
                    const auto store = nextShop(stores, rep.count, rep.count - i, s.frenchBalconies);
                    name = store.name;
                    end += store.bays;
                }
                // Store the sign index in the random part of the window ID.
                // Keep the circuit, glazing class and nonzero bit intact.
                if (spec.glass == Glass::Shop) id = (id & ~0x3eu) | (name << 1);
            }
            if (spec.glass==Glass::Shop) id=stone::historic::stockId(id,s,floor);
            if (spec.kind == WindowKind::Bay) addBay(m, f, cell, spec, wallS, spec.trimSurface, id, modLod);
            else addWindowModule(m, f, cell, spec, wallS, id, modLod);
            if (s.frenchBalconies && floor>0 && (front || face==2))
                juliet(m,f,openingIn(cell,spec),s.seed,rng::hash(s.seed,face,floor,i,0x68A),modLod);
            else if (s.windowGardens && tended && s.floors<=3 && (front || face==2) &&
                     spec.kind != WindowKind::Ribbon && spec.kind != WindowKind::CurtainWall &&
                     spec.kind != WindowKind::Storefront)
                windowGarden(m,f,cell,spec,rng::hash(s.seed,face,floor,i,0xB100),modLod);
        }
    }
    if (strips && lod == 0 && s.a.kind == WindowKind::CurtainWall && s.floors > 1) {
        m.surface = s.a.frameSurface;                                        
        for (int i = 0; i <= rep.count; ++i) {
            const float x = c + rep.step * float(i), hw = s.a.frame * 0.5f;
            m.block(f, {{std::max(x - hw, c), gh}, {std::min(x + hw, w - c), H}}, -s.a.depth, 0.16f);
        }
    }
}

}                  
