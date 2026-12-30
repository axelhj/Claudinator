#pragma once

#include "plan.hpp"
#include <optional>
#include <algorithm>

namespace town::travel {

// Even the outer ring can be entirely empty at sea. There is no local
// town square in that case, and the chart origin can be an ocean away.
inline bool needsRemoteRespawn(const Plan& plan) {
    return plan.frame().streaming && plan.towns().empty();
}

// The order matches J on the map. A region with no jet runway uses its
// first civil strip, with a freestanding machine beside the tower shop.
inline std::vector<const Airfield*> gateways(const Plan& plan) {
    std::vector<const Airfield*> fields;
    const Airfield* fallback=nullptr;
    for (const auto& a:plan.airfields()) {
        if (largeAirport(a)) fields.push_back(&a);
        else if (!a.military && !fallback) fallback=&a;
    }
    const auto focus=plan.frame().streaming ? plan.startCentre() : glm::dvec2(0.);
    std::stable_sort(fields.begin(),fields.end(),[&](auto* a,auto* b) {
        return glm::distance(focus,a->gate())<glm::distance(focus,b->gate());
    });
    if (fields.empty() && fallback) fields.push_back(fallback);
    return fields;
}

inline bool fallbackKiosk(const Plan& plan,const Airfield& a) {
    if (a.military || largeAirport(a)) return false;
    for (const auto& b:plan.airfields()) if (!b.military) {
        if (&b!=&a) return false;
        break;
    }
    return std::none_of(plan.airfields().begin(),plan.airfields().end(),largeAirport);
}

inline glm::dvec2 kiosk(const Airfield& a) {
    return largeAirport(a) ? glm::dvec2(-14.,a.apronTo()-23.5) : glm::dvec2(36.,a.apronTo()-8.);
}

inline RailPlatform gate(const Airfield& a) {
    const auto q=kiosk(a);
    const auto at=a.at(q.x,q.y);
    const double height=a.height+(largeAirport(a) ? .105 : .025);
    const auto arrival=at+1.48*a.side;
    return {{at.x,height,at.y},{arrival.x,height,arrival.y},-a.side};
}

inline bool sheltered(const Plan& plan,glm::dvec3 eye) {
    for (const auto& a:plan.airfields()) {
        if (!largeAirport(a) || eye.y<a.height || eye.y>a.height+12.) continue;
        const auto q=a.local({eye.x,eye.z});
        if (std::abs(q.x+18.)<36. && std::abs(q.y-a.apronTo()+25.)<12.) return true;
    }
    return false;
}

inline bool atAirport(const Plan& plan,glm::dvec3 feet) {
    for (const auto& a:plan.airfields()) {
        if (a.military || std::abs(feet.y-a.height)>1.) continue;
        const auto d=a.local({feet.x,feet.z})-kiosk(a);
        if (d.y>0. && glm::dot(d,d)<4.84 && (largeAirport(a) || fallbackKiosk(plan,a))) return true;
    }
    return false;
}

struct StationMachine {
    int station=-1, line=-1; // express stations have no local line
    bool local() const { return line>=0; }
};

// Use the same platform and tolerances for the prompt and the ticket list.
// The camera focus can be displaced from the passenger's actual feet.
inline StationMachine machine(const Plan& plan,glm::dvec3 feet) {
    auto near=[&](glm::dvec3 at) {
        const auto d=feet-at;
        return std::abs(d.y)<.9 && d.x*d.x+d.z*d.z<4.;
    };
    const auto& local=plan.localRail().stations;
    for (int n=0;n<int(local.size());++n)
        if (near(local[n].platform.machine)) return {n,local[n].line};
    const auto& rail=plan.railway();
    for (int n=0;n<int(rail.stations.size());++n) for (int side:{-1,1})
        if (near(rail.platform(rail.stations[n],side).machine)) return {n,-1};
    return {};
}

struct Arrival {
    glm::dvec3 at;
    glm::dvec2 forward;
    float yaw() const { return float(std::atan2(forward.x,-forward.y)); }
};

// Express numbers always come first. Branch stops never renumber an
// established destination or change which side the player arrives on.
inline std::optional<Arrival> arrival(const Plan& plan,int station,bool airport) {
    if (station<0) return {};
    auto n=std::size_t(station);
    if (airport) {
        const auto fields=gateways(plan);
        if (n>=fields.size()) return {};
        const auto p=gate(*fields[n]);
        return Arrival{p.arrival,p.right};
    }
    const auto& rail=plan.railway();
    if (n<rail.stations.size()) {
        const auto& stop=rail.stations[n];
        return Arrival{rail.platform(stop,stop.side).arrival,rail.dir(stop.s)};
    }
    n-=rail.stations.size();
    if (n>=plan.localRail().stations.size()) return {};
    const auto& p=plan.localRail().stations[n].platform;
    return Arrival{p.arrival,-p.right};
}
}
