#pragma once

#include "continental_villages.hpp"

namespace town {

// Approach the beach from a road already on the connected network. The
// shoreline field bends round bays, so re-sample its gradient as we go.
inline std::optional<glm::dvec2> beachSite(const terrain::Island& land, glm::dvec2 anchor) {
    auto site = anchor;
    for (int step=0; step<8; ++step) {
        const double shore = land.shore(site);
        if (shore >= 335. && shore <= 525.) return site;
        const auto across = [&](glm::dvec2 d) { return land.shore(site+d)-land.shore(site-d); };
        const glm::dvec2 gradient(across({175.,0.}),across({0.,175.}));
        const double scale = glm::length(gradient);
        if (scale < 25.) return {};
        site -= gradient/scale*std::clamp((shore-435.)*350./scale,-900.,1800.);
    }
    return {};
}

inline void addBeachVillages(const Plan& plan, RoadNet& net, std::vector<Neighbourhood>& hoods,
                             std::vector<Town>& towns) {
    if (net.roads.empty()) return;
    const auto& land = plan.island();
    RoadComponents network(net);
    const auto main = mainlandBackbone(net,network);
    std::vector<glm::dvec2> anchors;
    for (std::size_t i=0; i<net.roads.size(); ++i) {
        const auto& r = net.roads[i];
        if (r.hood >= 0 || r.kind != RoadKind::Arterial || r.intercity ||
            (network.root(i) != main && network.root(i) != network.root(0))) continue;
        for (const auto p : r.pts) {
            if (!anchors.empty() && glm::distance(p,anchors.back()) < 700.) continue;
            const double coast = land.shore(p);
            if (coast > 770. && coast < 9900.) anchors.push_back(p);
        }
    }

    int added = 0, attempts = 0;
    const auto place = [&](glm::dvec2 anchor, glm::dvec2 p) {
        const auto cell = layoutAt(p);
        const auto offset = glm::abs(layoutCentre(cell)-p);
        if (glm::distance(p,anchor) < 510. || std::max(offset.x,offset.y) > kLayoutSize*.5-300. ||
            plan.metro().tile(cell) || !plan.metro().roadsIn(cell).empty() ||
            !continentalRoadClear(plan,p,260.) || land.massif().reserves(p,400.) ||
            std::any_of(hoods.begin(),hoods.end(),[&](const auto& h) {
                return glm::distance(p,h.centre) < h.reach+1420. || layoutAt(h.centre)==cell;
            })) return false;
        // Reserve the entire street grid and its frontages on gently sloping,
        // buildable shore. Keep the entrance aligned with the incoming spur.
        const auto inland = glm::normalize(anchor-p);
        const glm::dvec2 along(-inland.y,inland.x);
        bool gentle = true;
        for (int u=-2; u<=2 && gentle; ++u) for (int v=-2; v<=2; ++v) {
            const auto q = p+inland*(u*77.)+along*(v*88.);
            if (land.shore(q) < 90. || land.height(q)<1.9 || slopeAt(land,q)>.11 ||
                !continentalRoadClear(plan,q,36.)) { gentle=false; break; }
        }
        if (!gentle) return false;
        bool occupied = false;
        for (const auto& r : net.roads) {
            for (std::size_t k=1; k<r.pts.size(); ++k)
                if (segmentDistance(p,r.pts[k-1],r.pts[k]) < 265.) { occupied=true; break; }
            if (occupied) break;
        }
        if (occupied) return false;
        ++attempts;
        return connectVillageSite(plan,net,hoods,towns,anchor,p,VillageSite::Beach);
    };
    const auto blocked=blockedVillageAnchors(net);
    for (const auto anchor : distributeSettlementAnchors(land,anchors)) {
        if (blocked.contains(JunctionKey(anchor))) continue;
        if (!continentalRoadClear(plan,anchor,28.)) continue;
        const auto site = beachSite(land,anchor);
        if (!site) continue;
        const auto axis=glm::normalize(anchor-*site);
        const glm::dvec2 along(-axis.y,axis.x);
        // A direct approach often lands on a headland. Look either way
        // along the coast for the next sheltered stretch of buildable sand.
        for (const double offset : {0.,850.,-850.,1700.,-1700.,2900.,-2900.}) {
            if (attempts>=40) return;
            const auto beach=beachSite(land,*site+along*offset);
            if (!beach || !place(anchor,*beach)) continue;
            if (++added>=8) return;
            break;
        }
    }
}

}
