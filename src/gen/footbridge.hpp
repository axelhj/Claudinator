#pragma once

#include "gen/city_meadow.hpp"
#include "plan.hpp"
#include "rng.hpp"

namespace gen::greenway {

// Use the same three spans for pedestrians, collision, and tree clearance.
// Piers stand outside the whole road corridor, including the sidewalks.
inline bool Footbridge::contains(Point p,double margin) const {
    const auto d=p-centre;
    const double x=glm::dot(d,axis);
    return std::abs(x)<=reach(x)+margin &&
           std::abs(glm::dot(d,Point(-axis.y,axis.x)))<=1.85+margin;
}

inline void Footbridge::mesh(std::vector<Vertex>& out,Point origin,int lod,bool collision) const {
    MeshBuilder m(out);
    const glm::vec3 up(0,1,0),side(-axis.y,0,axis.x);
    constexpr Surface concrete{Material::Concrete,{1.14f,1.08f,.96f}};
    constexpr Surface steel{Material::TrimPaint,{.17f,.36f,.39f}};
    constexpr Surface silver{Material::Aluminum,{.82f,.86f,.84f}};
    const auto point=[&](double x,double y) {
        const auto p=centre+axis*x-origin;
        return glm::vec3(p.x,y,p.y);
    };
    const auto panel=[&](glm::vec3 a,glm::vec3 b) {
        m.surface=concrete;
        m.beam(a-side*1.85f,b-side*1.85f,side*3.70f,-up*.42f);
        for (float sign:{-1.f,1.f}) {
            const auto across=side*sign;
            const auto start=a+across*1.68f,end=b+across*1.68f;
            m.surface=steel;
            m.beam(start-up*.46f,end-up*.46f,across*.16f,up*(collision || lod>=2 ? 1.57f : .65f));
            if (collision || lod>=2) continue;
            const int posts=int(std::ceil(glm::distance(a,b)/2.1f));
            const glm::vec3 along(axis.x,0,axis.y);
            for (int i=0;i<posts;++i) {
                const auto p=glm::mix(start,end,(i+.5f)/posts)+across*.04f;
                m.beam(p-along*.045f,p+along*.045f,across*.08f,up*1.09f);
            }
            m.surface=silver;
            for (float y:{.47f,.76f,1.05f})
                m.beam(start+up*y,end+up*y,across*.15f,up*.065f);
        }
    };
    panel(point(-span,deck),point(span,deck));
    for (double sign:{-1.,1.}) {
        const double run=reach(sign);
        const auto top=point(span*sign,deck);
        const auto foot=point(run*sign,sign<0. ? left : right);
        panel(top,foot);
        m.surface=concrete;
        const auto bottom=point(span*sign,(sign<0. ? leftPier : rightPier)-1.);
        const auto tangent=glm::vec3(axis.x,0,axis.y);
        const auto corner=side*1.17f+tangent*.42f;
        m.beam(bottom-corner,top-corner-up*.42f,tangent*.84f,side*2.34f);
        if (!collision && !lod) {
            // Narrow anti-slip strips show the direction and pitch of the ramp.
            const int count=int((run-span)/.55);
            m.surface={Material::TrimPaint,{.63f,.59f,.51f}};
            for (int i=1;i<count;++i) {
                const auto p=glm::mix(foot,top,float(i)/count)+up*.012f;
                m.quad(p,side*1.62f,glm::normalize((top-foot)*float(-sign))*.035f);
            }
        }
    }
}

// Finish both ramps before publishing any paths. A pavement beside the
// crossed street needs a return around the railings, with a level landing
// beyond the foot. A street ahead can be reached from the landing directly.
inline bool connectRamps(Park& park,auto& sites,const Footbridge& bridge,std::uint64_t seed) {
    std::vector<Walk> walks;
    for (double sign:{-1.,1.}) {
        const auto out=bridge.axis*sign;
        const Point side{-out.y,out.x};
        const auto foot=bridge.centre+out*bridge.reach(sign),landing=foot+out*6.;
        const auto clear=[&](Point a,Point b) {
            for (const auto& w:park.paths)
                if (w.sidewalk && town::segmentDistance(w.to,a,b)<6.) return false;
            const int count=int(std::ceil(glm::distance(a,b)/2.));
            for (int k=0;k<=count;++k) {
                const auto p=glm::mix(a,b,double(k)/count);
                if (park.driveway(p,3.) || (a!=foot && bridge.contains(p,3.))) return false;
            }
            return true;
        };
        if (!sites.passage(foot,landing) || !clear(foot,landing)) return false;
        const auto append=[&](Point a,Point b,bool curb) {
            walks.push_back({a,b,rng::hash(seed,0xF36A,int(walks.size())),curb});
        };
        append(foot,landing,false);
        bool linked=false;
        for (double shift:{0.,11.,-11.,18.,-18.}) {
            const auto corner=landing+side*shift;
            const auto mid=park.origin+grid::kCellSize*.5;
            if (glm::any(glm::greaterThan(glm::abs(corner-mid),Point(grid::kCellSize*.5-5.)))) continue;
            if (shift!=0. && (!sites.passage(landing,corner) || !clear(landing,corner))) continue;
            const auto end=sites.sidewalk(corner);
            if (!end || glm::dot(*end-bridge.centre,out)<3. || !clear(corner,*end)) continue;
            // Do not steer a return into the previous leg or place
            // the new kerb posts across an existing walk.
            if (glm::dot(*end-corner,shift==0. ? out : side*shift)<-1.) continue;
            if (std::any_of(park.paths.begin(),park.paths.end(),[&](const Walk& w) {
                return town::segmentDistance(*end,w.from,w.to)<5.;
            })) continue;
            if (shift!=0.) append(landing,corner,false);
            append(corner,*end,true);
            linked=true;
            break;
        }
        if (!linked) return false;
    }
    park.paths.insert(park.paths.end(),walks.begin(),walks.end());
    return true;
}

inline void addFootbridge(Park& park,auto& sites,const town::Plan& plan,grid::CellCoord cell) {
    if (!park.crossings.empty()) return;
    const auto seed=rng::hash(plan.seed(),0xF369,cell.x,cell.z);
    const bool rail=seed%4==0 && (!plan.railway().segmentsIn(cell).empty() || !plan.localRail().in(cell).empty());
    const bool street=(seed>>8)%5==0;
    if (!rail && !street) return;
    const auto& land=plan.island();
    const auto mid=park.origin+grid::kCellSize*.5;
    const auto roads=plan.roadsNear(cell,18.);
    const auto fits=[&](Point p) {
        return glm::all(glm::lessThan(glm::abs(p-mid),Point(grid::kCellSize*.5-10.)));
    };
    const auto candidate=[&](Point p,Point direction,double corridor,double height,const town::Road* road) {
        if (!fits(p) || std::abs(height-land.ground(p))>3.) return false;
        const Point axis(-direction.y,direction.x);
        const double span=corridor+3.+double((seed>>13)%6);
        const double deck=height+(road ? 6.85 : 9.45);
        const double reach=span+(road ? 17. : 23.);
        const auto a=p-axis*reach,b=p+axis*reach;
        if (!fits(a) || !fits(b)) return false;
        if (plan.onAirfield(p,reach) || plan.onHarbour(p,reach)) return false;
        for (const auto& ref:roads.roads) {
            const auto& other=*ref.road;
            if (&other==road) continue;
            const auto room=other.halfCorridor()+4.;
            for (std::size_t k=1;k<other.pts.size();++k) {
                const auto c=other.pts[k-1],d=other.pts[k];
                if (town::segmentDistance(c,a,b)<room || town::segmentDistance(d,a,b)<room ||
                    town::segmentDistance(a,c,d)<room || town::segmentDistance(b,c,d)<room ||
                    town::segmentCross(a,b,c,d)) return false;
            }
        }
        for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
            const auto lots=plan.plotsAt({cell.x+x,cell.z+z});
            for (const auto& ref:lots.plots)
                if (town::segmentDistance(ref.plot->centre,a,b)<.5*glm::length(ref.plot->size)+4.) return false;
        }
        for (const auto& post:plan.precincts()) if (town::segmentDistance(post.centre,a,b)<92.) return false;
        for (const auto& post:plan.outposts()) if (town::segmentDistance(post.centre,a,b)<200.) return false;
        for (const town::Track& track:plan.tracksIn(glm::min(a,b)-10.,glm::max(a,b)+10.))
            for (std::size_t k=1;k<track.pts.size();++k)
                if (town::segmentCross(a,b,track.pts[k-1],track.pts[k])) return false;
        for (double sign:{-1.,1.}) {
            const double bottom=land.ground(p+sign*axis*reach);
            if (deck-bottom<3. || deck-bottom>(reach-span)*.51) return false;
            for (double t=0.;t<=reach;t+=1.) {
                const auto q=p+axis*(sign*t);
                if (park.paved(q,3.) || plan.waterReserved(q,4.) || plan.parkCoverage(q)>.1f) return false;
                if ((road || t>=span) && plan.nearRail(q,2.)) return false;
                if (t>=span && land.ground(q)>glm::mix(deck,bottom,(t-span)/(reach-span))+.06) return false;
            }
        }
        const Footbridge bridge{p,axis,span,reach,reach,deck,land.ground(a)+.045,land.ground(b)+.045,
                               land.ground(p-axis*span),land.ground(p+axis*span),!road};
        if (!connectRamps(park,sites,bridge,seed)) return false;
        park.bridge=bridge;
        return true;
    };
    const auto crossRail=[&](const town::Railway& route) {
        for (auto k:route.segmentsIn(cell)) {
            if ((!route.tunnel.empty() && route.tunnel[k]) || (!route.bridge.empty() && route.bridge[k])) continue;
            const auto next=route.next(k);
            const auto p=(route.pts[k]+route.pts[next])*.5;
            if (!fits(p)) continue;
            const auto station=[&](const auto& stop){ return glm::distance(p,route.at(stop.s))<145.; };
            if (std::any_of(route.stations.begin(),route.stations.end(),station)) continue;
            const auto d=glm::normalize(route.pts[next]-route.pts[k]);
            if (candidate(p,d,town::kRailHalf,.5*(route.height[k]+route.height[next]),nullptr)) return true;
        }
        return false;
    };
    if (rail) {
        if (crossRail(plan.railway())) return;
        for (const auto index:plan.localRail().in(cell))
            if (crossRail(plan.localRail().lines[index].route)) return;
    }
    if (!street) return;
    for (const auto& ref:roads.roads) {
        const auto& road=*ref.road;
        if (road.width<8. || road.dirt || road.slip || road.layer) continue;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto a=road.pts[k-1],d=road.pts[k]-a;
            const double length=glm::length(d);
            if (length<16.) continue;
            const auto axis=d/length;
            const auto p=a+axis*std::clamp(glm::dot(mid-a,axis),8.,length-8.);
            if (!fits(p)) continue;
            const auto h=road.grade ? road.gradeAt(town::arcLength(road,p)) : town::roadHeight(land,p);
            if (candidate(p,axis,road.halfCorridor(),h,&road)) return;
        }
    }
}
} // namespace gen::greenway
