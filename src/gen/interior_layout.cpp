#include "gen/interior.hpp"
#include "gen/apartment_layout.hpp"
#include "gen/parcel_geometry.hpp"
#include "gen/historic_stock.hpp"
#include "gen/estate_rooms.hpp"
#include "gen/facility_rooms.hpp"
#include "gen/precinct_rooms.hpp"
#include "gen/workplace.hpp"
#include "gen/office_lobby.hpp"
#include "gen/house_access.hpp"
#include "gen/office_roof.hpp"
#include "rng.hpp"
#include <algorithm>
#include <cmath>
namespace gen {
namespace {
constexpr Surface plaster{Material::TrimPaint, {.73f, .70f, .64f}};
constexpr Surface wood{Material::TrimPaint, {.29f, .19f, .12f}};
constexpr Surface frame{Material::TrimPaint, {.24f, .26f, .28f}};

bool overlaps(Footprint a, Footprint b) {
    return glm::all(glm::lessThan(a.min, b.max)) && glm::all(glm::lessThan(b.min, a.max));
}

}              

static void planAtrium(InteriorPlan& p) {
    const auto& lobby = p.floors.front().bounds;
    const auto roll = rng::hash(p.seed, 0xA721) % 100;
    if ((p.use != InteriorUse::Office && p.use != InteriorUse::Tower) ||
        p.floors.size() < 2 || std::min(lobby.size().x, lobby.size().y) < 14.0f || roll >= 60) return;
    const auto half = glm::min(lobby.size() * .17f, glm::vec2(6.0f));
    const auto mid = lobby.centre() + glm::vec2(lobby.size().x * .10f, lobby.size().y * .08f);
    const Footprint opening{mid - half, mid + half};
    if (p.stairs && overlaps(*p.stairs, opening)) return;
    const int want = p.use == InteriorUse::Tower && roll < 17 ? 3 : 2;
    for (int i = 1; i < want; ++i) {
        const Footprint band = p.floors[std::size_t(i)].bounds.inset(1.25f);
        if (glm::any(glm::lessThan(opening.min, band.min)) || glm::any(glm::greaterThan(opening.max, band.max))) break;
        p.atrium = opening;
        p.atriumStoreys = i + 1;
    }
}

static bool planLift(InteriorPlan& p, Footprint core) {
    const auto mid=core.centre();
    const float nearDoor=core.max.y-5.3f;
    const float aisle=p.stairs->centre().x<mid.x ? 1.f : -1.f;
    if (p.switchback && !p.atrium && glm::all(glm::greaterThanEqual(core.size(), glm::vec2(12.f)))) {
        pairedCore(p, mid, aisle);
        return true;
    }
    const float side=mid.x+aisle*(core.size().x*.31f);
    for (float z : {nearDoor,mid.y-1.25f,core.min.y+2.f,mid.y+2.6f}) {
        for (float x : {mid.x,mid.x+aisle*1.65f,side,mid.x-aisle*2.4f}) {
            const Footprint box{{x-1.23f,z-1.25f},{x+1.23f,z+1.25f}};
            const Footprint lobby{box.min-.38f,box.max+glm::vec2(.38f,1.98f)};
            if (glm::any(glm::lessThan(lobby.min,core.min+.3f)) ||
                glm::any(glm::greaterThan(lobby.max,core.max-.3f))) continue;
            if (overlaps(lobby,{p.stairs->min-glm::vec2(.4f,1.1f),p.stairs->max+glm::vec2(.4f,1.1f)}) ||
                (p.atrium && overlaps(lobby,{p.atrium->min-.68f,p.atrium->max+.68f}))) continue;
            p.shaft=box;
            return true;
        }
    }
    return false;
}

static bool shopHouse(const InteriorPlan& p) {
    return p.use==InteriorUse::Shop && stone::historic::shopFacade(p.floors.front().facade);
}

void planInteriorCore(InteriorPlan& p) {
    const auto core=parcel::core(p.floors.back().bounds,p.outline);
    if (p.floors.size()<2 || core.size().x<=4.f || core.size().y<=5.f) return;
    const bool home=(p.use==InteriorUse::House || shopHouse(p)) && !p.apartments;
    const auto key=rng::hash(p.seed,0x71A2);
    const float rise = p.floors.front().top - p.floors.front().base;
    p.stairs = stairFootprint(core, home, p.seed, rise);
    p.switchback=(home || p.use==InteriorUse::Tower) && core.size().x>9.f &&
                 core.size().y > (home ? 8.5f : 8.75f) && (home ? key % 5 < 2 : rise > 6.f || key % 5 < 4);
    p.reverse=home && !p.switchback && (key/5)%2;
    p.enclosed=p.switchback || key/10%5 < (home ? 4 : 3);
    if (p.switchback) {
        const float width=home ? 2.52f : 3.08f;
        const float length = home ? 4.1f : std::clamp(1.19f + rise * .78f, 5.78f, core.size().y - 2.95f);
        const float offset=std::min(core.size().x*.16f,.67f+.39f*float(key/50%4));
        const float x=p.stairs->centre().x < core.centre().x ? core.min.x+offset : core.max.x-offset-width;
        const float z=core.min.y+1.52f+(core.size().y-length-2.55f)*(.18f+.3f*float(key/200%3));
        p.stairs=Footprint{{x,z},{x+width,z+length}};
    }
    if (hasGallery(p)) {
        const float z=core.centre().y-3.8f;
        p.stairs=Footprint{{p.door.x-1.26f,z},{p.door.x+1.26f,z+4.1f}};
        p.switchback=true;
        p.enclosed=p.reverse=false;
    }
    if (p.facility == Facility::None) planAtrium(p);
    if (p.use==InteriorUse::Tower && !planLift(p,core) && p.atrium) {
        p.atrium.reset();
        p.atriumStoreys=0;
        planLift(p,core);
    }
}

std::vector<InteriorPart> interiorStairs(const InteriorPlan& p, int from) {
    if (!p.stairs || from < 0 || from + 1 >= int(p.floors.size()) + int(p.roofParapet > 0)) return {};
    const auto& r = *p.stairs;
    const float y0 = from == 0 ? p.door.y : p.floors[std::size_t(from)].base;
    const float y1 = p.floors[std::size_t(from)].top;
    std::vector<InteriorPart> parts;
    const auto flight=[&](float left,float right,float a,float b,float low,float high) {
        const int steps = int(std::ceil((high-low)/.163f));
        for (int i=0; i<steps; ++i) {
            const float z0=glm::mix(a,b,float(i)/steps), z1=glm::mix(a,b,float(i+1)/steps);
            const float y=glm::mix(low,high,float(i+1)/steps);
            parts.push_back({{left,y-.18f,std::min(z0,z1)},{right,y,std::max(z0,z1)},wood});
        }
    };
    if (p.switchback) {
        const float mid=(y0+y1)*.5f, z=r.max.y-1.19f, x=r.centre().x;
        flight(r.min.x,x-.05f,r.min.y,z,y0,mid);
        parts.push_back({{r.min.x,mid-.18f,z},{r.max.x,mid,r.max.y},wood});
        flight(x+.05f,r.max.x,z,r.min.y,mid,y1);
    } else flight(r.min.x,r.max.x,p.reverse?r.max.y:r.min.y,p.reverse?r.min.y:r.max.y,y0,y1);
    return parts;
}

InteriorLayout interiorLayout(const InteriorPlan& p, int index) {
    if (p.residentialBlock) return apartments::Builder(p,index).build();
    if (policeFacility(p.facility)) return station::rooms(p,index);
    if (p.facility != Facility::None) return facilityRooms(p,index);
    InteriorLayout out;
    const auto& f = p.floors[std::size_t(index)];
    const auto room=parcel::core(f.bounds,p.outline);
    const Footprint b = room.inset(.31f);
    const float y = index == 0 ? p.door.y : f.base;
    const Footprint shell = room.inset(kInteriorWallDepth);
    const HouseAccess access(p,b,index);
    const bool dwelling=p.use==InteriorUse::House || (index && (p.apartments || shopHouse(p)));
    const bool house=(dwelling || p.apartments || shopHouse(p)) && !hasGallery(p);
    const auto add = [&](glm::vec3 lo, glm::vec3 hi, Surface surface, bool solid = true, bool partition = false) {
        const Footprint& limit = partition ? shell : b;
        const Footprint spot{{lo.x, lo.z}, {hi.x, hi.z}};
        if (glm::any(glm::lessThan(spot.min, limit.min)) || glm::any(glm::greaterThan(spot.max, limit.max)) ||
            glm::any(glm::lessThanEqual(hi - lo, glm::vec3(.012f)))) return;
        if (house && ((access.front && overlaps(spot,*access.front)) ||
                      (access.rear && overlaps(spot,*access.rear)))) return;
        if ((p.stairs && overlaps(spot, {p.stairs->min - glm::vec2(.42f, 1.05f), p.stairs->max + glm::vec2(.42f, 1.05f)})) ||
            (p.atrium && index < p.atriumStoreys && overlaps(spot, {p.atrium->min - .35f, p.atrium->max + .35f}))) return;
        if (p.shaft && overlaps(spot,{p.shaft->min-.18f,p.shaft->max+glm::vec2(.18f,2.f)})) return;
        if (index == 0 && spot.min.x < p.door.x + .64f && spot.max.x > p.door.x - .64f && spot.max.y > b.max.y - 2.35f) return;
        out.parts.push_back({lo, hi, surface, solid});
    };
    const auto wall = [&](glm::vec3 lo, glm::vec3 hi) { add(lo, hi, plaster, true, true); };
    const auto doorway = [&](float x, float z) {
        constexpr float opening = .52f, trim = .065f;
        const float top = std::min(y + 2.05f, f.top - .29f);
        add({x - .06f, top, z - opening}, {x + .06f, f.top - .16f, z + opening}, plaster);
        for (const float side : {-1.0f, 1.0f}) {
            const float edge = z + side * opening;
            add({x - .085f, y, edge - trim * .5f}, {x + .085f, top, edge + trim * .5f}, wood, false);
        }
        add({x - .085f, top - trim, z - opening - trim}, {x + .085f, top, z + opening + trim}, wood, false);
    };
    Rng r(rng::hash(p.seed, index, 0x720D));
    const auto furnish = [&](RoomUse use, Footprint room) {
        if (glm::any(glm::lessThan(room.size(), glm::vec2(1.35f)))) return;
        out.rooms.push_back({use, room});
        const float side = room.centre().x < b.centre().x ? 1.f : -1.f;
        const float edge = side > 0 ? room.min.x : room.max.x;
        const auto box = [&](float u, float v, float w, float d, float low, float high, Surface s, bool solid = false) {
            const float x = edge + side * u, z = room.min.y + v;
            if (u < w || v < d || u + w > room.size().x || v + d > room.size().y) return false;
            const auto before = out.parts.size();
            add({x - w, y + low, z - d}, {x + w, y + high, z + d}, s, solid);
            return out.parts.size() != before;
        };
        const float width = room.size().x, depth = room.size().y, mid = depth * .5f;
        const Surface fabric{Material::Cloth, r.chance(.5f) ? glm::vec3(.16f,.34f,.37f) : glm::vec3(.55f,.26f,.13f)};
        const Surface oak{Material::TrimPaint, {.55f,.34f,.18f}};
        const Surface dark{Material::TrimPaint, {.055f,.065f,.08f}};
        const auto plant = [&](float u, float v, float h) {
            if (!box(u,v,.16f,.16f,h,h+.31f,oak)) return;
            for (float dx : {-.12f,0.f,.12f})
                box(u+dx,v,.09f,.12f,h+.29f,h+(dx == 0 ? .89f : .65f),{Material::TrimPaint,{.12f,.32f,.11f}});
        };
        const auto table = [&](float u, float v, float w, float d, float h) {
            if (!box(u,v,w,d,h-.08f,h,oak,true)) return false;
            for (float dx : {w-.07f,.07f-w})
                for (float dz : {d-.07f,.07f-d}) box(u+dx,v+dz,.04f,.04f,0,h-.08f,wood,true);
            return true;
        };
        if (use == RoomUse::Living) {
            const float size = std::min(.99f,mid-.08f);
            if (box(.62f,mid,.51f,size,.08f,.48f,fabric,true)) {
                box(.22f,mid,.11f,size,.48f,.94f,fabric,true);
                for (float end : {mid-size+.11f,mid+size-.11f})
                    box(.69f,end,.42f,.11f,.48f,.68f,fabric);
                for (float v : {mid-.35f,mid+.35f}) box(.38f,v,.09f,.25f,.48f,.82f,plaster);
                box(1.66f,mid,1.08f,size+.24f,.004f,.024f,wood);
                if (box(1.66f,mid,1.f,size+.16f,.024f,.041f,fabric))
                    for (float end : {mid-size,mid+size}) box(1.66f,end,.98f,.026f,.041f,.056f,plaster);
                if (width > 3.05f) table(1.73f,mid,.31f,.62f,.47f);
                if (width > 4.65f && box(3.43f,mid,.24f,.84f,0,.49f,wood,true))
                    box(3.43f,mid,.055f,.66f,.49f,1.33f,dark);
            }
            if (depth > 2.85f) plant(.37f,.39f,0);
            if (depth > 4.1f && table(.52f,depth-.53f,.36f,.34f,.55f)) {
                box(.52f,depth-.53f,.04f,.04f,.55f,.96f,frame);
                box(.52f,depth-.53f,.2f,.19f,.96f,1.23f,plaster);
            }
        } else if (use == RoomUse::Hall && dwelling) {
            const float length = std::min(depth*.28f,2.4f);
            if (box(width*.5f,mid,.49f,length,.002f,.021f,fabric)) {
                for (float end : {mid-length+.1f,mid+length-.1f})
                    box(width*.5f,end,.49f,.034f,.021f,.037f,plaster);
            }
        } else if (use == RoomUse::Bedroom) {
            const float w = std::min(.76f,mid-.07f);
            if (box(1.09f,mid,1.f,w,.08f,.41f,wood,true)) {
                box(1.09f,mid,1.f,w,.41f,.59f,plaster);
                box(1.41f,mid,.68f,w,.59f,.65f,fabric);
                box(.46f,mid,.23f,w-.14f,.59f,.72f,plaster);
                box(.14f,mid,.06f,w,.41f,.93f,wood);
                if (depth > 3.1f) table(.41f,mid-1.18f,.31f,.3f,.62f);
                if (depth > 3.8f) box(.84f,depth-.38f,.76f,.3f,0,2.01f,oak,true);
            }
        } else if (use == RoomUse::Kitchen || use == RoomUse::Stock) {
            const int units = int((depth-.14f)/.65f);
            for (int i = 0; i < units; ++i) {
                const float v = .4f + .65f*i;
                if (i == 0 && units >= 4) {
                    if (box(.39f,v,.34f,.32f,0,1.87f,plaster,true))
                        box(.75f,v-.21f,.025f,.025f,.75f,1.44f,frame);
                    continue;
                }
                if (!box(.37f,v,.31f,.32f,0,.87f,oak,true)) continue;
                box(.38f,v,.34f,.325f,.87f,.95f,plaster);
                box(.69f,v,.015f,.298f,.16f,.66f,wood);
                box(.69f,v,.015f,.298f,.69f,.845f,wood);
                box(.714f,v,.02f,.13f,.74f,.77f,frame);
                if (i == 1) {
                    box(.38f,v,.21f,.24f,.95f,.98f,frame);
                    box(.17f,v,.025f,.025f,.98f,1.19f,frame);
                    box(.24f,v,.1f,.025f,1.18f,1.22f,frame);
                } else if (i == 2) {
                    for (float du : {.24f,.51f}) for (float dv : {-.14f,.14f})
                        box(du,v+dv,.09f,.09f,.95f,.97f,dark);
                    box(.71f,v,.02f,.25f,.26f,.68f,dark);
                    box(.735f,v,.016f,.2f,.56f,.6f,frame);
                } else if (i == 3) plant(.36f,v,.95f);
            }
            if (width > 3.4f && depth > 3.3f && r.chance(.6f))
                box(1.38f,.4f,.63f,.32f,0,.95f,oak,true);
            if (width > 4.2f && depth > 3.7f && table(2.42f,mid,.52f,.68f,.78f))
                for (float v : {mid-.98f,mid+.98f}) box(2.42f,v,.24f,.22f,0,.44f,fabric,true);
        } else if (use == RoomUse::Work || use == RoomUse::Sales) {
            const float pitch = r.uniform(3.2f,4.6f);
            const int rows = std::clamp(int(depth/4.f),1,4);
            const bool screens = r.chance(.5f);
            for (int row = 0; row < rows; ++row) {
                const float v = depth*(row+.5f)/rows;
                for (float u = 1.27f; u < width-.92f; u += pitch) {
                    if (!table(u,v,.86f,.45f,.79f)) continue;
                    if (use == RoomUse::Sales) {
                        if (shopHouse(p)) {
                            stone::historic::displayStock(stone::historic::trade(p.seed),box,u,v,r);
                            continue;
                        }
                        const Surface covers[] = {fabric, plaster, dark, {Material::TrimPaint,{.22f,.36f,.25f}}};
                        for (int j = -2; j <= 2; ++j) {
                            const float a = u + .3f*j;
                            const auto& cover = covers[r.below(4)];
                            const float h = r.uniform(.97f,1.23f);
                            box(a,v-.13f,.13f,.15f,.79f,h,cover);
                            box(a,v-.13f,.135f,.16f,h-.11f,h-.06f,plaster);
                            const int stack = r.range(1,3);
                            for (int k = 0; k < stack; ++k)
                                box(a,v+.23f,.13f,.14f,.79f+k*.061f,.85f+k*.061f,covers[r.below(4)]);
                        }
                        continue;
                    }
                    box(u,v-.19f,.07f,.06f,.79f,.99f,frame);
                    box(u,v-.19f,.33f,.04f,.98f,1.37f,dark);
                    box(u,v+.16f,.23f,.09f,.79f,.82f,frame);
                    box(u+.58f,v,.15f,.19f,.79f,.84f,plaster);
                    if (box(u, v + .76f, .28f, .23f, .33f, .44f, fabric, true)) {
                        box(u, v + .98f, .28f, .055f, .44f, .92f, fabric, true);
                        box(u, v + .76f, .046f, .046f, 0, .33f, dark);
                        box(u, v + .76f, .24f, .19f, 0, .055f, frame);
                    }
                    if (screens) box(u-.92f,v,.04f,.7f,0,1.35f,frame,true);
                }
            }
        } else if (use == RoomUse::Meeting) {
            const float length = std::min(1.52f, width*.5f-.25f);
            if (depth > 2.6f && table(width*.5f,mid,length,.65f,.78f)) {
                const bool dining = dwelling;
                if (dining) {
                    box(width*.5f,mid,length,.18f,.78f,.796f,fabric);
                    box(width*.5f,mid,.13f,.13f,.796f,.92f,plaster);
                    for (int j = -1; j <= 1; ++j) {
                        const float x = width*.5f+j*.08f, h = j == 0 ? 1.24f : 1.16f;
                        box(x,mid,.014f,.014f,.92f,h,{Material::TrimPaint,{.17f,.36f,.12f}});
                        box(x,mid,.049f,.052f,h,h+.09f,{Material::Cloth,{.91f,.52f,.18f}});
                    }
                }
                const int n = length > 1.22f ? 3 : 2;
                for (int j = 0; j < n; ++j) for (float dz : {-1.f,1.f}) {
                    const float u = width*.5f + ((j+.5f)*2.f/n-1.f)*length;
                    if (!box(u,mid+dz,.235f,.225f,.37f,.46f,fabric,true)) continue;
                    box(u,mid+dz*1.19f,.235f,.035f,.46f,.94f,fabric,true);
                    for (float dx : {-.18f,.18f}) for (float z : {-.17f,.17f})
                        box(u+dx,mid+dz+z,.031f,.031f,0,.37f,wood);
                    if (dining) box(u,mid+.42f*dz,.21f,.16f,.78f,.797f,plaster);
                    else box(u,mid+.41f*dz,.14f,.095f,.78f,.81f,dark);
                }
            }
            plant(.45f,.46f,0);
        }
    };
    if (p.use == InteriorUse::Industrial || p.use == InteriorUse::Civic) {
        publicRooms(out, p, index, b, y, add);
    } else if (hasGallery(p)) {
        estateRooms(p,index,shell,y,f.top-.16f,wall,doorway,furnish,add);
    } else if (dwelling) {
        const float mid = glm::mix(b.min.y,b.max.y,r.uniform(.41f,.59f));
        const int scheme = index == 0 ? r.range(0,2) : 0;
        const float x = access.x;
        const float hall = b.size().x < 6.f ? .68f : r.uniform(.69f,.91f);
        const float rearDoor = (mid+b.min.y)*.5f, frontDoor = (mid+b.max.y)*.5f;
        furnish(RoomUse::Hall, {{x-hall,b.min.y},{x+hall,b.max.y}});
        for (const float side : {-1.f,1.f}) {
            const float edge = x + side*hall;
            const float lo = side < 0 ? b.min.x : edge+.1f, hi = side < 0 ? edge-.1f : b.max.x;
            const bool stairSide = p.stairs && (p.stairs->centre().x-x)*side > 0;
            const bool open = scheme == 2 || (scheme == 1 && !stairSide) || hi-lo < 2.3f;
            if (!open) {
                wall({edge-.06f,y,shell.min.y},{edge+.06f,f.top-.16f,rearDoor-.52f});
                wall({edge-.06f,y,rearDoor+.52f},{edge+.06f,f.top-.16f,frontDoor-.52f});
                wall({edge-.06f,y,frontDoor+.52f},{edge+.06f,f.top-.16f,shell.max.y});
                doorway(edge,rearDoor);
                doorway(edge,frontDoor);
                if (frontDoor-rearDoor > 2.45f && r.chance(.7f)) {
                    const float z = (rearDoor+frontDoor)*.5f, a = edge-side*.095f;
                    add({a-.024f,y+1.12f,z-.45f},{a+.024f,y+1.83f,z+.45f},wood,false);
                    const float t = a-side*.03f;
                    add({t-.013f,y+1.17f,z-.4f},{t+.013f,y+1.78f,z+.4f},
                        {Material::TrimPaint,{.21f,.45f,.52f}},false);
                    const float n = t-side*.02f;
                    add({n-.012f,y+1.17f,z-.4f},{n+.012f,y+1.36f,z+.4f},
                        {Material::TrimPaint,{.12f,.25f,.23f}},false);
                }
                wall({side < 0 ? shell.min.x : edge,y,mid-.06f},
                     {side < 0 ? edge : shell.max.x,f.top-.16f,mid+.06f});
            }
            if (stairSide) {
                const float a = side < 0 ? p.stairs->max.x + .55f : p.stairs->min.x - .55f;
                const float u = a - side * .34f;
                if ((a-edge)*side > 1.65f && frontDoor-rearDoor > 2.7f) {
                    const float z = (rearDoor+frontDoor)*.5f;
                    for (int shelf = 0; shelf < 4; ++shelf) {
                        const float h = y + shelf*.35f;
                        add({u-.2f,h,z-.67f},{u+.2f,h+.05f,z+.67f},wood);
                        if (shelf == 3) break;
                        for (int j = -5; j <= 5; ++j) {
                            const float v = z+j*.11f;
                            const Surface cover{Material::TrimPaint, {r.uniform(.12f,.58f),.2f,r.uniform(.08f,.36f)}};
                            add({u-.14f,h+.05f,v-.047f},{u+.14f,h+r.uniform(.23f,.34f),v+.047f},cover,false);
                        }
                    }
                    for (float v : {z-.67f,z+.67f}) add({u-.2f,y,v-.03f},{u+.2f,y+1.1f,v+.03f},wood);
                }
                continue;
            }
            if (!index && !p.stairs && side < 0) {
                furnish(RoomUse::Bedroom,{{lo,mid+.1f},{hi,b.max.y}});
                furnish(RoomUse::Meeting,{{lo,b.min.y},{hi,mid-.1f}});
                continue;
            }
            furnish(index ? RoomUse::Bedroom : RoomUse::Kitchen,{{lo,b.min.y},{hi,mid-.1f}});
            furnish(index ? RoomUse::Bedroom : RoomUse::Living,{{lo,mid+.1f},{hi,b.max.y}});
        }
    } else if (!index && (p.use == InteriorUse::Tower || p.use == InteriorUse::Office)) {
        officeLobby(out, p, b, y);
    } else if (p.use == InteriorUse::Shop && !index) {
        const float z = glm::mix(b.min.y,b.max.y,r.uniform(.24f,.37f)), x = b.centre().x;
        wall({shell.min.x,y,z-.07f},{x-.56f,f.top-.16f,z+.07f});
        wall({x+.56f,y,z-.07f},{shell.max.x,f.top-.16f,z+.07f});
        furnish(RoomUse::Stock,{b.min,{b.max.x,z-.12f}});
        furnish(RoomUse::Sales,{{b.min.x,z+.12f},b.max});
    } else if (p.stairs && index) {
        officeFloor(out, p, index, b, furnish);
    } else furnish(RoomUse::Work, b);
    return out;
}

}
