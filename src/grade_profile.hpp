#pragma once

namespace {

constexpr double kSmooth = 12.0;
constexpr double kMaxGrade = 0.12;
constexpr double kMaxJunctionAllowance = 0.25;

std::vector<double> arcsOf(const Road& r) {
    std::vector<double> at(r.pts.size(), 0.0);
    for (std::size_t i = 1; i < r.pts.size(); ++i) at[i] = at[i - 1] + glm::length(r.pts[i] - r.pts[i - 1]);
    return at;
}

std::vector<double> window(const std::vector<double>& v, int w, bool max) {
    std::vector<double> out(v.size());
    for (std::size_t i = 0; i < v.size(); ++i) {
        const std::size_t a = i >= std::size_t(w) ? i - std::size_t(w) : 0, b = std::min(v.size() - 1, i + std::size_t(w));
        double acc = max ? -1e18 : 0.0;
        for (std::size_t k = a; k <= b; ++k) acc = max ? std::max(acc, v[k]) : acc + v[k];
        out[i] = max ? acc : acc / double(b - a + 1);
    }
    return out;
}

// Sample the full road width for local approaches. A regional highway
// with an existing flyover already has a surveyed profile everywhere
// else, including the approaches to its other valley crossings.
RoadProfile buildProfile(const Road& r,const terrain::Island& island,const std::vector<GradePin>& junctions,
                         const RoadProfile* regional=nullptr) {
    const std::vector<double> at = arcsOf(r);
    const int n = int(std::ceil(at.back() / kGradeStep)) + 1;

    std::vector<double> raw(static_cast<std::size_t>(n), 0.0);
    std::vector<double> local;
    if (regional) {
        local.resize(raw.size());
        for (const auto& span:r.grade->spans) {
            const auto first=std::max(0,int((span.s0-province::approachReach)/kGradeStep));
            for (int i=first;i<n && i*kGradeStep<=span.s1+province::approachReach;++i) {
                const double s=i*kGradeStep;
                const double d=std::max(span.s0-s,s-span.s1);
                local[i]=std::max(local[i],1.-glm::smoothstep(24.,province::approachReach,d));
            }
        }
    }
    std::size_t seg = 1;
    const double hw = r.halfCorridor() + 0.5;
    const int across = std::max(2, int(std::ceil(2.0 * hw / 2.0)));
    for (int i = 0; i < n; ++i) {
        const double s = std::min(i * kGradeStep, at.back());
        while (seg + 1 < r.pts.size() && at[seg] < s) ++seg;
        if (regional && !local[i]) { raw[i]=regional->grade[i]; continue; }
        const glm::dvec2 a = r.pts[seg - 1], b = r.pts[seg];
        const double len = std::max(at[seg] - at[seg - 1], 1e-9);
        const glm::dvec2 d = (b - a) / len, side(-d.y, d.x), p = a + d * (s - at[seg - 1]);
        if (mountainRoad(r)) {
            raw[std::size_t(i)] = island.ground(p) + .16;
            continue;
        }
        double h = -1e18;
        for (int k = 0; k <= across; ++k) h = std::max(h, island.ground(p + side * (-hw + 2.0 * hw * k / across)));
        raw[std::size_t(i)] = h + 0.12;
    }
    const int w = int(std::round(kSmooth / kGradeStep));
    std::vector<double> g = window(window(raw, w, !mountainRoad(r)), w, false);
    if (regional) for (int i=0;i<n;++i) g[i]=glm::mix(double(regional->grade[i]),g[i],local[i]);
    if (r.grade->joins) {
        const auto ends = *r.grade->joins;
        constexpr double slope = .11;
        g.front() = ends.x;
        for (int i=1;i<n;++i) {
            const double remaining = std::max(0.,at.back()-i*kGradeStep);
            const double target = std::clamp(g[i],ends.y-slope*remaining,ends.y+slope*remaining);
            const double run = std::min(kGradeStep,at.back()-(i-1)*kGradeStep);
            g[i] = g[i-1]+kGradeStep*std::clamp((target-g[i-1])/run,-slope,slope);
        }
        RoadProfile profile;
        profile.grade.assign(g.begin(),g.end());
        return profile;
    }
    for (const auto& bridge : r.grade->spans) {
        for (int i = int(bridge.s0 / kGradeStep); i < n && i * kGradeStep <= bridge.s1; ++i) {
            double& y = g[std::size_t(i)];
            y = std::max(y, bridge.top(i * kGradeStep, y));
        }
    }
    std::vector<double> drop(g.size(), kMaxGrade * kGradeStep);
    if (r.kind == RoadKind::Highway) limitMotorwayGrade(r, at, kMaxGrade * kGradeStep, drop);
    for (std::size_t i = 1; i < g.size(); ++i) g[i] = std::max(g[i], g[i - 1] - drop[i - 1]);
    for (std::size_t i = g.size() - 1; i-- > 0;) g[i] = std::max(g[i], g[i + 1] - drop[i]);
    RoadProfile profile;
    profile.grade.assign(g.begin(), g.end());
    for (const auto& pin : junctions) {
        const double s = at[pin.vertex];
        const double pull = roadHeight(island, r.pts[pin.vertex]) - profile.baseHeight(s);

        const double allowance = std::clamp(-0.35 * pull, 0.0, kMaxJunctionAllowance);
        profile.pins.push_back({s, pin.preserveClearance ? std::max(allowance, pull) : pull});
    }
    return profile;
}

}
