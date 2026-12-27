#pragma once

#include "continental_villages.hpp"
#include "terrain_islets.hpp"

namespace town::archipelago {

// Work seawards from a junction on the mainland network. Keep the existing
// mainland coast intact and leave enough deep water for the first channel.
struct Site {
    glm::dvec2 junction, beach, out;
    double side;
    glm::dvec2 at(double x, double y) const {
        return beach+out*x+glm::dvec2(-out.y,out.x)*(side*y);
    }
    std::array<glm::dvec2,3> centres() const {
        return {at(368.,0.),at(911.,52.),at(842.,554.)};
    }
};

inline bool clearWater(const Plan& plan, const Site& site) {
    for (const auto c : site.centres()) {
        if (!plan.bounds().contains(grid::cellAt(c.x,c.y)) || plan.onHarbour(c,640.) ||
            plan.onAirfield(c,340.) || plan.nearRail(c,360.) || plan.waterReserved(c,310.)) return false;
        for (int x=-3; x<=3; ++x) for (int y=-3; y<=3; ++y) {
            if (x*x+y*y>12) continue;
            const auto p=c+glm::dvec2(x*82.,y*82.);
            if (plan.island().shore(p)>-22. || plan.island().ground(p)>-1.) return false;
        }
    }
    return true;
}

inline bool clearStreets(const Plan& plan, const Site& site) {
    const auto a=site.junction, b=site.beach;
    for (const auto& h : plan.hoods())
        if (segmentDistance(h.centre,a,b)<h.reach+60.) return false;
    const auto centres=site.centres();
    const auto lo=glm::min(glm::min(a,b),glm::min(centres[0],glm::min(centres[1],centres[2])))-365.;
    const auto hi=glm::max(glm::max(a,b),glm::max(centres[0],glm::max(centres[1],centres[2])))+365.;
    for (const auto& r : plan.roads().roads) for (std::size_t k=1; k<r.pts.size(); ++k) {
        const auto p=r.pts[k-1], q=r.pts[k];
        if (glm::any(glm::greaterThan(glm::min(p,q),hi)) || glm::any(glm::lessThan(glm::max(p,q),lo))) continue;
        for (const auto c : centres) if (segmentDistance(c,p,q)<336.) return false;
        if (p==a || q==a) {
            const auto d=p==a ? q-p : p-q;
            if (glm::length(d)<15. || glm::dot(glm::normalize(d),site.out)>.68 || r.highwayRoute()) return false;
            continue;
        }
        if (segmentCross(p,q,a,centres[0]) || segmentDistance(p,a,centres[0])<18. ||
            segmentDistance(q,a,centres[0])<18. || segmentDistance(a,p,q)<18.) return false;
    }
    return true;
}

inline std::optional<Site> locate(const Plan& plan) {
    const auto& net=plan.roads();
    const auto& land=plan.island();
    if (net.roads.empty()) return {};
    RoadComponents network(net);
    const auto mainland=mainlandBackbone(net,network);
    std::vector<glm::dvec2> candidates;
    for (std::size_t i=0; i<net.roads.size(); ++i) {
        const auto& r=net.roads[i];
        if (r.hood>=0 || r.kind!=RoadKind::Arterial || r.intercity ||
            (network.root(i)!=network.root(0) && network.root(i)!=mainland)) continue;
        for (const auto p : r.pts) {
            if (glm::length(p)>140000. || (!candidates.empty() && glm::distance(p,candidates.back())<120.)) continue;
            const double coast=land.shore(p);
            if (coast>145. && coast<2800.) candidates.push_back(p);
        }
    }
    std::stable_sort(candidates.begin(),candidates.end(),[](auto p,auto q) { return glm::dot(p,p)<glm::dot(q,q); });
    for (const auto p : candidates) {
        if (!continentalRoadClear(plan,p,48.) || plan.metro().tile(layoutAt(p))) continue;
        if (std::any_of(plan.hoods().begin(),plan.hoods().end(),[&](const auto& h) {
            return glm::distance(p,h.centre)<h.reach+60.;
        })) continue;
        const auto across=[&](glm::dvec2 d) { return land.shore(p-d)-land.shore(p+d); };
        const glm::dvec2 gradient(across({175.,0.}),across({0.,175.}));
        if (glm::length(gradient)<64.) continue;
        auto out=glm::normalize(gradient);
        for (const double turn : {0.,.55,-.55}) {
            const auto axis=glm::normalize(out+turn*glm::dvec2(-out.y,out.x));
            double previous=land.ground(p), distance=0.;
            for (double d=32.; d<=3200.; d+=32.) {
                const auto q=p+axis*d;
                const double h=land.ground(q);
                if (land.shore(q)<=0. || h<=0.) { distance=d-16.; break; }
                if (std::abs(h-previous)>3. || plan.onHarbour(q,390.) || plan.onAirfield(q,50.) ||
                    plan.nearRail(q,60.) || plan.waterReserved(q,48.) || plan.metro().tile(layoutAt(q))) break;
                previous=h;
            }
            if (distance<148.) continue;
            const auto shore=p+axis*distance;
            if (land.ground(shore-axis*88.)<.75) continue;
            for (const double side : {1.,-1.}) {
                Site site{p,shore,axis,side};
                if (clearWater(plan,site) && clearStreets(plan,site)) return site;
            }
        }
    }
    return {};
}

inline void addLand(terrain::Island& land, const Site& site) {
    const auto centres=site.centres();
    Rng random(rng::hash(land.seed(),0x151E7));
    terrain::IsletGroup group;
    const glm::dvec2 sizes[]={{169.,192.},{199.,177.},{200.,157.}};
    for (int i=0; i<3; ++i)
        group.add({centres[i],site.out,sizes[i],random.uniform(3.2f,i==1 ? 3.4f : 5.4f),random.uniform(0.f,6.28f)});
    // A few undeveloped outcrops in the lee of the inhabited islands.
    for (const auto at : {site.at(410.,391.),site.at(290.,498.),site.at(1236.,369.),
                          site.at(1175.,645.),site.at(809.,-313.),site.at(962.,-345.)}) {
        if (land.shore(at)>-190.) continue;
        const double a=random.uniform(-1.5f,1.5f);
        group.add({at,{std::sin(a),std::cos(a)},{random.uniform(36.f,73.f),random.uniform(20.f,51.f)},
                   random.uniform(2.f,8.f),random.uniform(0.f,6.28f)});
    }
    land.setIslets(std::move(group));
}

inline void addBridge(RoadNet& net, const terrain::Island& land, glm::dvec2 from, glm::dvec2 to, bool cable) {
    const auto axis=glm::normalize(to-from);
    Viaduct span;
    span.road=net.roads.size();
    span.river=true;
    // Leave sidewalks and junctions on level ground at either end.
    span.s0=14.;
    span.s1=glm::distance(from,to)-14.;
    span.h0=roadHeight(land,from+axis*span.s0);
    span.h1=roadHeight(land,to-axis*14.);
    span.ramp=76.;
    span.rise=5.9;
    span.a0=span.s0+span.ramp;
    span.a1=span.s1-span.ramp;
    if (cable) span.pylons={span.a0,span.a1};
    net.viaducts.push_back(span);
    net.roads.push_back({RoadKind::Arterial,11.,0.,-1,false,{from,from+axis*span.s0,from+axis*span.a0,
                         from+axis*span.a1,to-axis*14.,to},0,-1});
}

inline void add(const Plan& plan, terrain::Island& land, RoadNet& net, std::vector<Neighbourhood>& hoods,
                std::vector<Town>& towns, std::vector<Plot>& plots, std::vector<Harbour>& ports) {
    const auto site=locate(plan);
    if (!site) return;
    addLand(land,*site);
    const auto centres=site->centres();
    Town city;
    city.city=city.continental=true;
    city.population=9500;
    city.centre=centres[1];
    city.firstHood=int(hoods.size());
    city.hoods=3;
    const int id=int(towns.size());
    towns.push_back(city);
    // Use the ordinary street frontage allocator on just these blocks.
    // Include the bridge approaches as exclusions during lot subdivision.
    RoadNet local;
    std::vector<Neighbourhood> districts{hoods.front()};
    const glm::dvec2 pitch[]={{50.,58.},{65.,55.},{68.,46.}};
    for (int i=0; i<3; ++i) {
        Neighbourhood hood;
        hood.centre=centres[i];
        hood.angle=std::atan2(site->out.y,site->out.x);
        hood.zone=i==2 ? grid::Zone::Residential : grid::Zone::Downtown;
        hood.reach=240.;
        hood.oldTown=i==0;
        hood.town=id;
        hood.archipelago=hood.dense=true;
        hood.site=i==0 ? PublicSite::Plaza : i==1 ? PublicSite::Paseo : PublicSite::None;
        districts.push_back(hood);
        hoods.push_back(hood);
        for (const bool across : {false,true}) for (int row=-2; row<=2; ++row) {
            Road r{row==0 ? RoadKind::Collector : RoadKind::Street,row==0 ? 8. : 6.,2.,i+1,false,{},0,id};
            for (int col=-2; col<=2; ++col) {
                const int x=across ? row : col, y=across ? col : row;
                r.pts.push_back(hood.centre+hood.u()*(x*pitch[i].x)+hood.v()*(y*pitch[i].y));
            }
            local.roads.push_back(std::move(r));
        }
    }
    const auto end=[&](int i, int x, int y) {
        const auto& h=districts[i+1];
        return h.centre+h.u()*(x*pitch[i].x)+h.v()*(y*pitch[i].y*site->side);
    };
    const auto foot=site->beach-site->out*100.;
    local.roads.push_back({RoadKind::Arterial,kCountryWidth,0.,-1,false,{site->junction,foot},0,-1});
    addBridge(local,land,foot,end(0,-2,0),true);
    addBridge(local,land,end(0,2,0),end(1,-2,0),false);
    addBridge(local,land,end(1,0,2),end(2,0,-2),false);
    // Give the outer waterfront a working harbour. The pier opens into
    // open sea, away from both the bridges and the small skerries.
    const auto mouth=end(1,2,0);
    const Harbour marina{HarbourKind::Marina,mouth+site->out*88.,site->out,79.,67.,land.ground(mouth)+.12,true};
    levelHarbour(land,marina);
    ports.push_back(marina);
    local.roads.push_back({RoadKind::Arterial,kCountryWidth,0.,-1,false,{mouth,marina.gate()},0,-1});
    gradeRoads(local,land);
    for (auto p : buildPlots(land,districts,local)) {
        if (p.hood<=0 || marina.covers(p.centre,.5*glm::length(p.size)+1.)) continue;
        p.hood+=city.firstHood-1;
        plots.push_back(p);
    }
    for (auto span : local.viaducts) {
        span.road+=net.roads.size();
        net.viaducts.push_back(span);
    }
    for (auto& r : local.roads) {
        r.continental=true;
        if (r.hood>=0) r.hood+=city.firstHood-1;
        net.roads.push_back(std::move(r));
    }
}

}
