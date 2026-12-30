#include "plan.hpp"
#include "road_runs.hpp"
#include "plan_sites.hpp"
#include "rng.hpp"

#include <algorithm>

namespace town {

double Plan::trackDistance(glm::dvec2 p,double within) const {
    if (!sites_ || within>PlanSites::halo) return town::trackDistance(tracks_,p,within);
    double d=std::numeric_limits<double>::max();
    for (const auto id:sites_->bucket(PlanSites::cell(p))) {
        const auto& t=tracks_[id];
        if (p.x<t.lo.x-within || p.x>t.hi.x+within || p.y<t.lo.y-within || p.y>t.hi.y+within) continue;
        for (std::size_t k=1;k<t.pts.size();++k) d=std::min(d,segmentDistance(p,t.pts[k-1],t.pts[k]));
    }
    return d;
}

Plan::TrackView Plan::tracksIn(glm::dvec2 lo,glm::dvec2 hi) const {
    TrackView out;
    if (sites_) sites_->visit(tracks_,lo,hi,[&](const Track& t) { out.emplace_back(t); });
    else for (const auto& t:tracks_)
        if (t.hi.x>=lo.x && t.lo.x<=hi.x && t.hi.y>=lo.y && t.lo.y<=hi.y) out.emplace_back(t);
    return out;
}

bool Plan::onAirfield(glm::dvec2 p,double margin) const {
    if (sites_) return sites_->onAirfield(p,margin);
    for (const auto& a:airfields_) if (a.covers(p,margin)) return true;
    return false;
}

bool Plan::onHarbour(glm::dvec2 p,double margin) const {
    if (sites_) return sites_->onHarbour(p,margin);
    for (const auto& h:harbours_) if (h.covers(p,margin)) return true;
    return false;
}

RoadView Plan::roadsNear(glm::dvec2 lo, glm::dvec2 hi) const {
    RoadView view;
    const auto intersects = [&](const Road& road,std::size_t start,std::size_t end) {
        for (std::size_t i=start; i<end; ++i) {
            const auto a=glm::min(road.pts[i-1],road.pts[i]),b=glm::max(road.pts[i-1],road.pts[i]);
            if (b.x>=lo.x && a.x<=hi.x && b.y>=lo.y && a.y<=hi.y) return true;
        }
        return false;
    };
    const auto overlaps=[&](std::size_t i) {
        if (i>=roads_.bounds.size()) return true;
        const auto& b=roads_.bounds[i];
        return b.lo.x<=hi.x && b.hi.x>=lo.x && b.lo.y<=hi.y && b.hi.y>=lo.y;
    };
    if (runs_) {
        // Several runs of one winding highway may touch the same cell.
        // Restore authored order before returning references to consumers.
        std::vector<std::size_t> ids;
        runs_->visit(lo,hi,[&](const RoadRuns::Run& run) {
            if (overlaps(run.road) && intersects(roads_.roads[run.road],run.first,run.end))
                ids.push_back(run.road);
        });
        std::sort(ids.begin(),ids.end());
        ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
        for (auto i:ids) view.roads.push_back({&roads_.roads[i],i});
    } else for (std::size_t i=0;i<roads_.roads.size();++i) {
        const auto& road=roads_.roads[i];
        if (overlaps(i) && intersects(road,1,road.pts.size())) view.roads.push_back({&road,i});
    }
    country_.append(*this, view, lo, hi);
    if (metro_.metros().empty() && !frame_.streaming) return view;
    const auto min = layoutAt(lo), max = layoutAt(hi);
    for (int z = min.y; z <= max.y; ++z)
        for (int x = min.x; x <= max.x; ++x) {
            auto tile = roadLayout({x, z});
            if (!tile) continue;
            for (std::size_t i = 0; i < tile->roads.size(); ++i)
                if (intersects(tile->roads[i],1,tile->roads[i].pts.size()))
                    view.roads.push_back({&tile->roads[i], rng::hash(seed(), 0x70AD, x, z, i)});
            view.tiles.push_back(std::move(tile));
        }
    return view;
}

} // namespace town
