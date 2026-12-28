#include "battle_crew.hpp"

#include <cmath>

namespace battle {
namespace {

using V=glm::vec3;
constexpr float pi=3.14159265f;

// The largest group has 23 members. Keep a clear aisle behind the
// firing line and never put a guard or a casualty over the shaft.
V post(const Dugout& d,int id) {
    const float side=id%2 ? 1.f : -1.f;
    const float x=side*(1.45f+.665f*((id-1)/2));
    return {x,d.floor(x),.24f+.04f*std::sin(id*4.3f)};
}

struct Route {
    std::array<V,10> points;
    float length=0.f;
    Route(const Dugout& d,int id,int chair) {
        const auto start=post(d,id),seat=d.seat(chair);
        const float side=std::copysign(1.f,start.x),aisle=std::copysign(1.48f,seat.x);
        points={start,V(start.x,start.y,-.43f),V(side*.895f,d.floor(0),-.43f),
                V(side*.895f,d.floor(0),.10f),V(0,d.floor(0),.10f),V(0,seat.y,.10f),
                V(0,seat.y,-1.35f),V(aisle,seat.y,-1.35f),V(aisle,seat.y,seat.z),seat};
        for (std::size_t i=1;i<points.size();++i) length+=glm::distance(points[i-1],points[i]);
    }

    V sample(const Dugout& d,float s,bool down,float& yaw,Posture& posture) const {
        for (std::size_t i=1;i<points.size();++i) {
            const V a=points[i-1],b=points[i];
            const float length=glm::distance(a,b);
            if (s<=length && length>0.f) {
                auto p=glm::mix(a,b,s/length);
                if (i==2) p.y=d.floor(p.x);
                if (i==5) posture=Posture::Climbing;
                else {
                    const auto v=down ? b-a : a-b;
                    yaw+=std::atan2(v.x,v.z);
                }
                return p;
            }
            s-=length;
        }
        return points.back();
    }
};

Key section(Key k) { return k&~Key(63); }
}

glm::dvec2 Crew::map(const Dugout& d,const Unit& u) {
    const auto at=d.world(post(d,u.id));
    return {at.x,at.z};
}

void Crew::Section::update(double now,const Unit& u,std::span<const Unit> roster,
                           bool leaving,bool playerClimbing) {
    if (now==last) return;
    const float dt=float(std::clamp(now-last,0.,.12));
    Key alive=0,ordered=0;
    for (const auto& member:roster) {
        if (member.side!=u.side || member.group!=u.group || member.id<=0) continue;
        alive|=seat(member.id);
        if (member.sheltered) ordered|=seat(member.id);
    }
    const bool starting=last<0.;
    last=now;
    if (changing && !(alive&seat(changing))) changing=0;
    for (int& occupant:occupants) if (occupant && !(alive&seat(occupant))) occupant=0;

    // A group can be larger than its shelter. Give individual shelter
    // orders priority, then rotate one guard at a time through the room.
    // Keep occupied chairs stable when a different soldier dies.
    Key resting=0;
    int count=0;
    if (!leaving && d.shelter) {
        for (int i=1;i<=23 && count<d.seats;++i) {
            if (!(ordered&seat(i))) continue;
            resting|=seat(i);
            ++count;
        }
        const int offset=(int(now/24.)+u.group*5)%23;
        for (int i=0;i<23 && count<(d.seats+1)/2;++i) {
            const Key next=seat(1+(offset+i)%23);
            if (!(alive&next) || (resting&next) || !(alive&~(resting|next))) continue;
            resting|=next;
            ++count;
        }
    }

    if (!changing && (starting || !playerClimbing)) {
        for (int i=0;i<d.seats;++i) {
            const int id=occupants[i];
            if (!id) continue;
            if (resting&seat(id)) resting&=~seat(id);
            else {
                changing=id;
                chair=i;
                descending=false;
                progress=Route(d,id,i).length;
                break;
            }
        }
        for (int i=0;!changing && i<d.seats && resting;++i) {
            if (occupants[i]) continue;
            int id=1;
            while (!(resting&seat(id))) ++id;
            resting&=~seat(id);
            if (starting) occupants[i]=id;
            else {
                changing=id;
                chair=i;
                descending=true;
                progress=0.f;
            }
        }
    }
    waiting=playerClimbing;
    if (changing && !waiting) {
        const Route path(d,changing,chair);
        if (leaving) descending=false;
        progress+=(descending ? 1.f : -1.f)*dt*2.15f;
        if (progress>=path.length || progress<=0.f) {
            occupants[chair]=descending ? changing : 0;
            changing=0;
        }
    }
    if (leaving) {
        for (int id=1;id<=23;++id) {
            if (id==changing || std::find(occupants.begin(),occupants.end(),id)!=occupants.end()) continue;
            exit[id]+=dt*2.6f;
        }
    } else exit.fill(0.f);
}

std::optional<Person> Crew::Section::position(const Unit& u,Key k) const {
    float heading=float(std::atan2(d.front.x,d.front.y));
    auto p=post(d,u.id);
    Posture posture=Posture::Standing;
    const bool moving=(changing==u.id && !waiting) || exit[u.id]>0.f;
    const auto sitter=std::find(occupants.begin(),occupants.end(),u.id);
    if (changing==u.id) {
        p=Route(d,u.id,chair).sample(d,progress,descending,heading,posture);
    } else if (sitter!=occupants.end()) {
        p=d.seat(int(sitter-occupants.begin()));
        p.y+=.46f;
        heading-=std::copysign(pi*.5f,p.x);
        posture=Posture::Seated;
    } else if (exit[u.id]>0.f) {
        // Step into the rear aisle, then leave by the nearest ramp.
        const float back=p.z+.43f;
        const float side=std::copysign(1.f,p.x);
        p.z-=std::min(back,exit[u.id]);
        p.x+=side*std::max(0.f,exit[u.id]-back);
        if (std::abs(p.x)>10.f) return {};
        p.y=d.floor(p.x);
        heading+=exit[u.id]<back ? pi : side*pi*.5f;
    } else {
        const bool sentry=(u.id+u.group)%4==0;
        if (u.sheltered || (u.hidden && !sentry)) posture=Posture::Crouching;
        heading+=.18f*std::sin(u.id*2.3f);
    }
    const float phase=posture==Posture::Climbing ? p.y*9.7f : float(last*(moving ? 7.2 : .63)+u.id*1.7);
    Person person{u.kind,d.world(p),heading,u.side,phase,moving,k,posture};
    if (changing==u.id && std::abs(p.x)<(p.y< -3.f ? 1.2f : 2.1f) && p.z> -2.f)
        person.ladder=d.key;
    return person;
}

std::uint32_t Crew::lastSite(Key k) const {
    const auto it=sections_.find(section(k));
    return it==sections_.end() ? 0 : it->second.d.key;
}

std::optional<Person> Crew::place(const Unit& u,Key k,const Dugout* d,double now,std::span<const Unit> roster,
                                  bool playerClimbing) {
    if (u.id<1 || u.id>23) return {};
    const auto group=section(k);
    auto it=sections_.find(group);
    if (it==sections_.end()) {
        if (!d) return {};
        it=sections_.try_emplace(group).first;
    }
    auto& squad=it->second;
    if (!d && (u.work || now-squad.last>1.)) {
        sections_.erase(it);
        return {};
    }
    if (d) {
        if (squad.d.key!=d->key || squad.d.shelter!=d->shelter || now-squad.last>1.) squad=Section{};
        squad.d=*d;
    }
    squad.update(now,u,roster,!d,playerClimbing);
    if (!d && std::all_of(squad.exit.begin()+1,squad.exit.end(),[](float s){return s>10.f;})) {
        sections_.erase(it);
        return {};
    }
    return squad.position(u,k);
}

void Crew::forget(int side,int group) {
    std::erase_if(sections_,[&](const auto& entry) {
        return sideOf(entry.first)==side && groupOf(entry.first)==group;
    });
}

void Crew::casualty(Person& dead) const {
    const auto it=sections_.find(section(dead.key));
    if (it==sections_.end()) return;
    const auto& d=it->second.d;
    auto p=d.local(dead.at);
    if (std::abs(p.x)>10.f || p.z>1.f || p.z< -5.8f) return;
    const bool shaft=std::abs(p.x)<.82f && std::abs(p.z)<.80f;
    if (d.shelter && (p.y< -1.86f || shaft)) {
        p.y=-4.53f;
        p.x=glm::clamp(p.x,-1.64f,1.64f);
    } else p.y=d.floor(p.x)+.02f;
    dead.at=d.world(p);
    dead.up={0,1,0};
    dead.heading=float(std::atan2(d.front.x,d.front.y))+(p.x>0 ? -.5f : .5f)*pi;
}

}
