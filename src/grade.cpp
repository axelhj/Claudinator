                                                                                                 
#include "roads.hpp"

#include "grid.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace town {
namespace {

constexpr double kPinReach = 40.0;                                                      
constexpr double kPinGrade = 0.08;                                                                  
constexpr double kSmooth = 12.0;                                                   
constexpr double kMaxGrade = 0.12;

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

}              

double Road::gradeAt(double s) const {
    if (grade.empty()) return 0.0;
    const double x = std::clamp(s / kGradeStep, 0.0, double(grade.size() - 1));
    const std::size_t i = std::min(std::size_t(x), grade.size() - 1), j = std::min(i + 1, grade.size() - 1);
    double h = grade[i] + (grade[j] - grade[i]) * (x - double(i));
                                                                                           
    const auto b = std::upper_bound(pins.begin(), pins.end(), s, [](double v, glm::dvec2 p) { return v < p.x; });
    const auto pull = [&](glm::dvec2 pin, double gap) {
        const double reach = std::min(std::max(kPinReach, 1.5 * std::abs(pin.y) / kPinGrade), gap * 0.5);
        const double t = std::clamp(std::abs(s - pin.x) / std::max(reach, 1e-6), 0.0, 1.0);
        return pin.y * (1.0 - t * t * (3.0 - 2.0 * t));
    };
    const double gap = (b != pins.end() && b != pins.begin()) ? b->x - (b - 1)->x : 1e18;
    if (b != pins.begin()) h += pull(*(b - 1), gap);
    if (b != pins.end()) h += pull(*b, gap);
    return h;
}

void gradeRoads(RoadNet& net, const terrain::Island& island, bool onlyExisting) {
    const auto key = [](glm::dvec2 p) { return grid::pack(std::int32_t(std::llround(p.x * 10.0)), std::int32_t(std::llround(p.y * 10.0))); };
    std::unordered_map<std::uint64_t, int> roadsAt;                              
    for (const Road& r : net.roads) {
        std::vector<std::uint64_t> mine;
        for (const glm::dvec2 p : r.pts) mine.push_back(key(p));
        std::sort(mine.begin(), mine.end());
        mine.erase(std::unique(mine.begin(), mine.end()), mine.end());
        for (const std::uint64_t k : mine) ++roadsAt[k];
    }
    for (std::size_t ri = 0; ri < net.roads.size(); ++ri) {
        Road& r = net.roads[ri];
        if (r.hood >= 0 || r.kind == RoadKind::Ring || r.pts.size() < 2 || (onlyExisting && r.grade.empty())) continue;
        if (std::any_of(net.viaducts.begin(), net.viaducts.end(), [&](const Viaduct& v) { return v.road == ri; })) continue;
        const std::vector<double> at = arcsOf(r);
        const int n = int(std::ceil(at.back() / kGradeStep)) + 1;
                                                                                                 
                                                                                    
        std::vector<double> raw(static_cast<std::size_t>(n), 0.0);
        std::size_t seg = 1;
        const double hw = r.halfCorridor() + 0.5;
        const int across = std::max(2, int(std::ceil(2.0 * hw / 2.0)));
        for (int i = 0; i < n; ++i) {
            const double s = std::min(i * kGradeStep, at.back());
            while (seg + 1 < r.pts.size() && at[seg] < s) ++seg;
            const glm::dvec2 a = r.pts[seg - 1], b = r.pts[seg];
            const double len = std::max(at[seg] - at[seg - 1], 1e-9);
            const glm::dvec2 d = (b - a) / len, side(-d.y, d.x), p = a + d * (s - at[seg - 1]);
            double h = -1e18;
            for (int k = 0; k <= across; ++k) h = std::max(h, island.ground(p + side * (-hw + 2.0 * hw * k / across)));
            raw[std::size_t(i)] = h + 0.12;
        }
        const int w = int(std::round(kSmooth / kGradeStep));
        std::vector<double> g = window(window(raw, w, true), w, false);                                
                                                                                              
                                                            
        const double drop = kMaxGrade * kGradeStep;
        for (std::size_t i = 1; i < g.size(); ++i) g[i] = std::max(g[i], g[i - 1] - drop);
        for (std::size_t i = g.size() - 1; i-- > 0;) g[i] = std::max(g[i], g[i + 1] - drop);
        r.grade.assign(g.begin(), g.end());
        r.pins.clear();                                                     
                                                                                                
        std::vector<glm::dvec2> pins;
        for (std::size_t k = 0; k < r.pts.size(); ++k)
            if (k == 0 || k + 1 == r.pts.size() || roadsAt[key(r.pts[k])] >= 2)
                pins.push_back({at[k], roadHeight(island, r.pts[k]) - r.gradeAt(at[k])});
        r.pins = std::move(pins);
    }
}

}                   
