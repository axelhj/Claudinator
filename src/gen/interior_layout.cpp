#include "gen/interior.hpp"
#include "gen/apartment_layout.hpp"
#include "gen/parcel_geometry.hpp"
#include "gen/domestic_furniture.hpp"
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
using fitout::plaster;
using fitout::wood;
using fitout::shopHouse;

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
        fitout::furnish(out,p,b,y,dwelling,r,add,use,room);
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
