#pragma once

struct Station {
    double s;
    glm::dvec2 c, n;
    double room[2]{18.,18.};
    glm::dvec2 along() const { return glm::normalize(glm::dvec2(n.y, -n.x)); }
};

std::vector<Station> stations(const town::Road& r, const town::Viaduct& v) {
    std::vector<Station> out;
    const double from = v.localSpan() ? v.s0 - kRoadPiece : 0.;
    const double to = v.localSpan() ? v.s1 + kRoadPiece : std::numeric_limits<double>::infinity();
    double arc = 0.;
    for (std::size_t i = 0; i + 1 < r.pts.size() && arc < to; ++i) {
        const auto d = r.pts[i + 1] - r.pts[i];
        const double len = glm::length(d);
        if (len > 1e-9 && arc + len >= from) {
            const auto sides = roadparts::roadSides(r, i, len);
            const auto add = [&](double t) {
                if (arc + t >= from && arc + t <= to)
                    out.push_back({arc + t, r.pts[i] + d * (t / len), sides.at(t)});
            };
            if (out.empty()) add(0.);
            double start = 0.;
            for (double next = kRoadPiece; start < len - 1e-6; next += kRoadPiece) {
                const double stop = std::min(len, next);
                while (start < stop - 1e-6) {
                    start = roadparts::deckCut(v, arc, start, stop);
                    add(start);
                }
            }
        }
        arc += len;
    }
    return out;
}

// A province motorway can carry a viaduct several kilometres long.
// Limit support and lamp lookups to the part crossing this cell. The
// extra sample of overlap includes corner crossings with no owned vertex.
struct LocalChainage {
    double first=1.e30,last=-1.e30;

    LocalChainage(const std::vector<Station>& stations,grid::CellCoord cell) {
        const auto centre=grid::cellOrigin(cell)+grid::kCellSize*.5;
        constexpr double reach=kRoadPiece+.01;
        for (const auto& q:stations) {
            const auto delta=glm::abs(q.c-centre);
            if (std::max(delta.x,delta.y)>grid::kCellSize*.5+reach) continue;
            first=std::min(first,q.s-reach);
            last=std::max(last,q.s+reach);
        }
    }
    bool contains(double s) const { return first<=s && s<=last; }
    double pole() const {
        return kPoleEvery*(.5+std::max(0.,std::ceil(first/kPoleEvery-.5)));
    }
};

inline bool valleyDeck(const town::Road& r,const town::Viaduct& v) {
    return r.continental && r.kind==town::RoadKind::Highway && r.width>=town::kHighwayWidth &&
           v.crossing && !v.river && v.under.empty();
}
