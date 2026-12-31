#include "gen/occupants.hpp"
#include "gen/interior_wreck.hpp"
#include "gen/parcel_geometry.hpp"
#include "gen/room_walk.hpp"

namespace gen {
namespace {

struct Residents {
    const InteriorPlan& plan;
    int level;
    InteriorLayout layout;
    Rng random;
    std::uint64_t seed;
    std::vector<Occupant> people;

    std::uint64_t id() const { return rng::hash(seed,people.size()); }

    // Reject a badly obstructed seat even if the cushion itself fits.
    // The backrest lies just behind the hips, with room in front for knees.
    bool usable(const InteriorSeat& seat) const {
        const auto at=glm::vec2(seat.at.x,seat.at.z);
        const auto shoulder=glm::vec2(.242f)+glm::abs(seat.facing)*(-.115f);
        const auto p=at+seat.facing*.025f;
        const auto q=at+seat.facing*.413f;
        for (const auto& actor:people)
            if (glm::distance(at,actor.route.front())<.703f) return false;
        for (const auto& part:layout.parts) {
            if (part.hi.y<=seat.at.y+.034f || part.lo.y>=seat.at.y+1.082f) continue;
            const auto lo=glm::vec2(part.lo.x,part.lo.z),hi=glm::vec2(part.hi.x,part.hi.z);
            if (indoor::contains({lo-shoulder,hi+shoulder},p)) return false;
            if (part.lo.y<=seat.at.y+.129f && indoor::contains({lo-.158f,hi+.158f},q)) return false;
        }
        return true;
    }

    void group(Footprint area,int count,bool onDuty=false,bool warehouse=false) {
        if (glm::any(glm::lessThan(area.size(),glm::vec2(.61f)))) return;
        const float y=level ? plan.floors[level].base : plan.door.y;
        std::vector<const InteriorSeat*> available;
        if (!warehouse) for (const auto& seat:layout.seats)
            if (indoor::contains(area,{seat.at.x,seat.at.z})) available.push_back(&seat);
        const auto start=people.size();
        const auto sit=[&](bool first) {
            while (!available.empty()) {
                const auto n=first ? 0u : random.below(std::uint32_t(available.size()));
                const auto& seat=*available[n];
                available[n]=available.back();
                available.pop_back();
                first=false;
                if (!usable(seat)) continue;
                people.push_back({id(),seat.officer,seat.at.y-y,seat.facing,{{seat.at.x,seat.at.z}}});
                return true;
            }
            return false;
        };
        // One occupied desk always faces the door at a precinct. Scatter
        // staff and visitors at other seats before planning aisle routes.
        const int seated=count==1 ? int(onDuty || random.chance(.62f)) : count-1;
        int n=0;
        while (n<seated && sit(onDuty && !n)) ++n;
        if (n>=count) return;
        indoor::Walk walk(plan,level,area,layout,warehouse);
        for (std::size_t k=start;k<people.size();++k) {
            const auto& a=people[k];
            walk.blockAt(a.route.front(),.63f);
            walk.blockAt(a.route.front()+a.facing*.447f,.52f);
        }
        for (int paths=0;n<count && paths<2;++paths) {
            auto path=walk.route(random);
            if (path.empty()) break;
            walk.reserve(path);
            const auto dir=glm::normalize(path[1]-path[0]);
            people.push_back({id(),onDuty,0,dir,std::move(path)});
            ++n;
        }
        if (!n) sit(false);
    }

    void hallway(Footprint hall) {
        // Stay to one side of the common passage. A visitor following
        // the centreline from the door to the lift can pass either way.
        const auto side=plan.stairs->centre().x<plan.door.x ? 1.f : -1.f;
        const float x=hall.centre().x+.596f*side;
        const float rear=hall.min.y+.95f,front=hall.max.y-(level ? 1.f : 2.12f);
        glm::vec2 a{x,rear},b{x,front};
        if (random.chance(.5f)) std::swap(a,b);
        people.push_back({id(),false,0,glm::normalize(b-a),{a,b}});
    }

    void populate() {
        const auto& f=plan.floors[level];
        const auto floor=parcel::core(f.bounds,plan.outline).inset(.618f);
        if (plan.residentialBlock) {
            for (const auto& unit:layout.units) {
                const int count=unit.rooms>=4 && random.chance(.76f) ? 2 : 1;
                group(unit.bounds.inset(.414f),count);
            }
            for (const auto& room:layout.rooms) {
                if (room.unit) continue;
                if (room.use==RoomUse::Sales) group(room.bounds.inset(.438f),1);
                if (room.use==RoomUse::Hall || room.use==RoomUse::Lobby) {
                    if (std::abs(room.bounds.centre().x-plan.door.x)<.09f) hallway(room.bounds);
                    else group(room.bounds.inset(.424f),1);
                }
            }
            if (!people.empty()) return;
        }
        if (plan.hall) {
            if (!level) group(plan.hall->bounds.inset(.825f),2,false,true);
            if (plan.hall->officeFace<0) return;
            group(floor,1);
            return;
        }
        const float area=floor.size().x*floor.size().y;
        const auto posts=std::clamp(int(1+area/52.f),2,8);
        const bool duty=policeFacility(plan.facility);
        if (duty) group(floor,posts,true);
        else if (plan.use==InteriorUse::House || (level && plan.apartments))
            group(floor,area>48.f && random.chance(.74f) ? 2 : 1);
        else group(floor,random.range(std::max(1,posts/2),posts));
    }
};
}

std::vector<Occupant> occupants(const InteriorPlan& plan,int level) {
    if (level<0 || level>=int(plan.floors.size())) return {};
    if (plan.use==InteriorUse::Barn || plan.use==InteriorUse::Shed) return {};
    if (wreckedLevel(plan,level) || fire::slabGone(plan.breaches,plan.floors[level].base)) return {};
    const auto key=rng::hash(plan.seed,level,0xC4A1);
    Residents group{plan,level,interiorLayout(plan,level),Rng(key),key,{}};
    group.populate();
    return std::move(group.people);
}

}
