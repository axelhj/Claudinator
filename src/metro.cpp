#include "metro.hpp"

#include "airfields.hpp"

#include "rng.hpp"
#include "roads.hpp"
#include "terrain.hpp"
#include "towns.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <unordered_set>

namespace town {
namespace {

constexpr double kPi = std::numbers::pi;
constexpr int kSectors = 24;
constexpr std::array<double, 3> kRings{0.24, 0.45, 0.65};
glm::dvec2 direction(double angle) { return {std::cos(angle), std::sin(angle)}; }

glm::dvec2 ringPoint(const Metro& metro, double r, int sector) {
    const double phase = 0.17 * double(metro.town % 6);
    const double a = phase + 2.0 * kPi * (sector % kSectors) / kSectors;
    const double reach = 1.0 + 0.11 * std::sin(3.0 * a + phase) + 0.07 * std::cos(5.0 * a);
    const double heading = a + 0.09 * r * std::sin(2.0 * a + phase);
    return metro.centre + metro.radius * r * reach * direction(heading);
}

double slope(const terrain::Island& land, glm::dvec2 p) {
    constexpr double d = 250.0;
    const double x = land.height(p + glm::dvec2(d, 0.0)) - land.height(p - glm::dvec2(d, 0.0));
    const double z = land.height(p + glm::dvec2(0.0, d)) - land.height(p - glm::dvec2(0.0, d));
    return glm::length(glm::dvec2(x, z)) / (2.0 * d);
}

District landUse(glm::dvec2 offset, double radius, double shore, double steep, double phase) {
    const double d = glm::length(offset), r = d / radius;
    const double a = std::atan2(offset.y, offset.x) - phase;
    if (r < 0.15) return District::Midtown;
    if (r < 0.38 && std::abs(std::sin(3.0 * a)) < 0.28) return District::Commercial;
    if (r < 0.48) return District::InnerResidential;
    if (shore < 2600.0 || (r < 0.72 && std::cos(2.0 * a) > 0.91 && steep < 0.06))
        return District::Industrial;
    if ((r < 0.7 && steep > 0.055 && std::sin(a) < -0.35) || (shore < 4300.0 && std::cos(a) < -0.5))
        return District::Upscale;
    if (r < 0.8 && std::abs(std::sin(3.0 * a)) < 0.13) return District::Commercial;
    return District::Suburb;
}

bool roadSite(const terrain::Island& land, glm::dvec2 p) {
    return land.shore(p) > 85.0 && slope(land, p) < 0.13;
}

std::optional<glm::dvec2> ringAnchor(const terrain::Island& land, const Metro& metro, double radius, int sector) {
    for (double offset : {0.0, -0.024, 0.024, -0.057, 0.057}) {
        const glm::dvec2 p = ringPoint(metro, radius + offset, sector);
        if (roadSite(land, p)) return p;
    }
    return std::nullopt;
}

bool buildable(const terrain::Island& land, glm::dvec2 a, glm::dvec2 b, double maxGrade, std::span<const Airfield> fields) {
    const double length = glm::distance(a, b);
    const int steps = std::max(1, int(std::ceil(length / kMetroRoadSample)));
    const glm::dvec2 along = (b - a) / length, shoulder = 12.0 * glm::dvec2(-along.y, along.x);
    double previous = land.height(a);
    for (int i = 0; i <= steps; ++i) {
        const glm::dvec2 p = glm::mix(a, b, double(i) / steps);
        const auto landAt = land.sample(p);
        if (landAt.shore < 60.0 || (i > 0 && std::abs(landAt.height - previous) > maxGrade * length / steps))
            return false;
        if (std::any_of(fields.begin(), fields.end(), [&](const Airfield& field) { return field.covers(p, 45.0); }))
            return false;
        // The carriageway has to fit on the hillside as well as along the grade.
        if (std::abs(land.height(p + shoulder) - landAt.height) > 2.8 ||
            std::abs(land.height(p - shoulder) - landAt.height) > 2.8)
            return false;
        previous = landAt.height;
    }
    return true;
}

std::vector<glm::dvec2> corridor(const terrain::Island& land, glm::dvec2 a, glm::dvec2 b,
                                 MetroRoadKind kind, bool allowDetour, std::span<const Airfield> fields) {
    const double length = glm::distance(a, b);
    if (length < 200.0) return {};
    const glm::dvec2 d = (b - a) / length, side(-d.y, d.x);
    const double grade = kind == MetroRoadKind::Arterial ? kMetroArterialGrade : kMetroHighwayGrade;
    Rng r(rng::hash(land.seed(), 0xC022, int(a.x), int(a.y), int(b.x), int(b.y)));
    const double localBend = r.uniform(-0.09f, 0.09f);
    const int segments = std::clamp(int(std::ceil(length / 700.0)), 3, 32);
    const auto offsets = std::array{localBend, 0.0, -0.13, 0.13, -0.24, 0.24};
    for (std::size_t k = 0; k < (allowDetour ? offsets.size() : 2); ++k) {
        std::vector<glm::dvec2> points{a};
        const double bend = std::clamp(offsets[k] * length, -2200.0, 2200.0);
        for (int i = 1; i <= segments; ++i) {
            const double t = double(i) / segments;
            const glm::dvec2 p = glm::mix(a, b, t) + side * (4.0 * t * (1.0 - t) * bend);
            if (!buildable(land, points.back(), p, grade, fields)) break;
            points.push_back(p);
        }
        if (points.size() == std::size_t(segments + 1)) return points;
    }
    return {};
}

}  // namespace

const DistrictTile* MetroLayout::tile(glm::ivec2 cell) const {
    const auto it = districts_.find(grid::pack(cell.x, cell.y));
    return it == districts_.end() ? nullptr : &it->second;
}

const std::vector<std::size_t>& MetroLayout::roadsIn(glm::ivec2 cell) const {
    static const std::vector<std::size_t> none;
    const auto it = roadIndex_.find(grid::pack(cell.x, cell.y));
    return it == roadIndex_.end() ? none : it->second;
}

District MetroLayout::district(glm::dvec2 p) const {
    const auto* t = tile(layoutAt(p));
    return t ? t->use : District::Rural;
}

MetroLayout buildMetros(const terrain::Island& land, const std::vector<Town>& towns, grid::Bounds bounds,
                         std::span<const Airfield> fields) {
    MetroLayout out;
    if (towns.empty()) return out;
    const Town& city = towns.front();
    const double radius = std::clamp(1000.0 * std::sqrt(city.population / (2450.0 * kPi)), 3500.0, 39500.0);
    glm::dvec2 centre = radius >= 16000.0
        ? land.mainCentre() + land.beachDir() * (land.mainlandRadius() * 0.28)
        : city.centre;
    if (land.shore(layoutCentre(layoutAt(centre))) < 650.0) {
        const auto start = layoutAt(centre);
        double nearest = 1e9;
        auto fit = centre;
        for (int z = -4; z <= 4; ++z)
            for (int x = -4; x <= 4; ++x) {
                const auto p = layoutCentre(start + glm::ivec2(x, z));
                const double distance = glm::distance(centre, p);
                if (distance < nearest && land.shore(p) >= 650.0 && roadSite(land, p))
                    fit = p, nearest = distance;
            }
        centre = fit;
    }
    out.metros_.push_back({0, city.population, centre, radius, {centre}});

    // The regional footprint grows around one connected urban area.
    for (std::size_t i = 0; i < out.metros_.size(); ++i) {
        const Metro& metro = out.metros_[i];
        const auto min = layoutAt(metro.centre - metro.radius * 1.08);
        const auto max = layoutAt(metro.centre + metro.radius * 1.08);
        const auto core = layoutAt(metro.centre);
        Rng r(rng::hash(land.seed(), 0x4E7A01, metro.town));
        const double phase = r.uniform(0.0f, float(2.0 * kPi));
        for (int z = min.y; z <= max.y; ++z)
            for (int x = min.x; x <= max.x; ++x) {
                const glm::ivec2 cell(x, z);
                const glm::dvec2 p = layoutCentre(cell), d = p - metro.centre;
                const double distance = glm::length(d);
                const double fringe = 0.98 + 0.10 * std::sin(5.0 * std::atan2(d.y, d.x) + phase);
                const double shore = land.shore(p);
                if (shore < 600.0 || distance > metro.radius * fringe || !bounds.contains(grid::cellAt(p.x, p.y))) continue;
                const auto* existing = out.tile(cell);
                const bool downtown = cell == core;
                if (existing && !downtown &&
                    (existing->use == District::Downtown || glm::distance(out.metros_[existing->metro].centre, p) < distance)) continue;
                const double steep = slope(land, p);
                // A steep point in a 2 km district can coexist with buildable land. The
                // neighbourhood generator and each road still check their own sites.
                out.districts_.insert_or_assign(grid::pack(x, z),
                    DistrictTile{cell, i, downtown ? District::Downtown : landUse(d, metro.radius, shore, steep, phase)});
            }
    }

    using Path = std::vector<glm::dvec2>;
    std::vector<Path> centreLinks;
    auto& metro = out.metros_.front();
    const auto primary = layoutAt(metro.centre);
    const auto tileKey = [](glm::ivec2 cell) { return grid::pack(cell.x, cell.y); };

    // Remove pockets cut off by a strait or steep terrain before picking centres.
    std::unordered_set<std::uint64_t> connected{tileKey(primary)};
    std::vector<glm::ivec2> queue{primary};
    for (std::size_t n = 0; n < queue.size(); ++n)
        for (const glm::ivec2 d : {glm::ivec2{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const auto next = queue[n] + d;
            if (out.tile(next) && connected.insert(tileKey(next)).second) queue.push_back(next);
        }
    std::erase_if(out.districts_, [&](const auto& entry) { return !connected.contains(entry.first); });

    const int wanted = std::clamp(city.population / 2300000 + 2, 2, 6);
    const double spacing = std::max(1750.0, .145 * radius);
    Rng shape(rng::hash(land.seed(), 0xC37E));
    const double startAngle = shape.uniform(0.0f, float(2.0 * kPi));
    for (int attempt = 0; attempt < 64 && int(metro.centres.size()) < wanted; ++attempt) {
        const double a = startAngle + 2.399963229728653 * attempt;
        const double distance = radius * shape.uniform(.23f, radius < 7000.0 ? .70f : .52f);
        const auto p = layoutCentre(layoutAt(centre + direction(a) * distance));
        if (!out.tile(layoutAt(p)) || !roadSite(land, p) ||
            std::any_of(metro.centres.begin(), metro.centres.end(), [&](glm::dvec2 c) { return glm::distance(c, p) < spacing; }))
            continue;
        auto starts = metro.centres;
        std::stable_sort(starts.begin(), starts.end(), [&](glm::dvec2 x, glm::dvec2 y) {
            return glm::distance(x, p) < glm::distance(y, p);
        });
        for (const auto entry : starts) {
            auto path = corridor(land, entry, p, MetroRoadKind::Arterial, true, fields);
            if (path.empty()) continue;
            metro.centres.push_back(p);
            centreLinks.push_back(std::move(path));
            auto& hub = out.districts_.at(tileKey(layoutAt(p)));
            hub.use = District::Downtown;
            for (const glm::ivec2 d : {glm::ivec2{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                const auto hit = out.districts_.find(tileKey(hub.cell + d));
                if (hit != out.districts_.end() && hit->second.use == District::Suburb) hit->second.use = District::Midtown;
            }
            break;
        }
    }

    // Reserve the best coastal and level inland districts. Scan coordinates in a stable order.
    for (std::size_t i = 0; i < out.metros_.size(); ++i) {
        const Metro& metro = out.metros_[i];
        const auto min = layoutAt(metro.centre - metro.radius * 1.08);
        const auto max = layoutAt(metro.centre + metro.radius * 1.08);
        DistrictTile* docks = nullptr;
        DistrictTile* airport = nullptr;
        double dockScore = 1e9, airportScore = 1e9;
        for (int z = min.y; z <= max.y; ++z)
            for (int x = min.x; x <= max.x; ++x) {
                const auto it = out.districts_.find(grid::pack(x, z));
                if (it == out.districts_.end()) continue;
                DistrictTile& tile = it->second;
                if (tile.metro != i || tile.use == District::Downtown || tile.use == District::Midtown) continue;
                const glm::dvec2 p = layoutCentre(tile.cell);
                const double shore = land.shore(p), d = glm::distance(p, metro.centre), grade = slope(land, p);
                const double coast = shore + 0.025 * d + 16000.0 * grade;
                const double flat = std::abs(d - 0.70 * metro.radius) + 160000.0 * grade;
                if (shore < 3800.0 && coast < dockScore) docks = &tile, dockScore = coast;
                if (shore >= 3800.0 && flat < airportScore) airport = &tile, airportScore = flat;
            }
        if (docks) docks->use = District::Docks;
        if (airport) airport->use = District::Airport;
    }

    for (std::size_t i = 0; i < out.metros_.size(); ++i) {
        const Metro& metro = out.metros_[i];
        const auto append = [&](const Path& path, MetroRoadKind kind) {
            for (std::size_t k = 1; k < path.size(); ++k) {
                const auto p = path[k - 1], q = path[k];
                const glm::ivec2 lo = layoutAt(glm::min(p, q)), hi = layoutAt(glm::max(p, q));
                const std::size_t id = out.roads_.size();
                out.roads_.push_back({p, q, kind, i});
                for (int z = lo.y; z <= hi.y; ++z)
                    for (int x = lo.x; x <= hi.x; ++x) out.roadIndex_[grid::pack(x, z)].push_back(id);
            }
        };
        const auto add = [&](glm::dvec2 a, glm::dvec2 b, MetroRoadKind kind, bool detour) {
            const auto path = corridor(land, a, b, kind, detour, fields);
            append(path, kind);
            return !path.empty();
        };
        for (const auto& path : centreLinks) append(path, MetroRoadKind::Arterial);

        // Bypass arcs bend around land that a circular route could not cross.
        using Ring = std::array<std::optional<glm::dvec2>, kSectors>;
        std::array<Ring, kRings.size()> active{};
        const bool multiple = metro.radius > 9000.0;
        for (std::size_t k = multiple ? 0 : kRings.size() - 1; k < kRings.size(); ++k) {
            Ring anchors;
            for (int s = 0; s < kSectors; ++s) anchors[s] = ringAnchor(land, metro, kRings[k], s);
            for (int s = 0; s < kSectors; ++s) {
                const int next = (s + 1) % kSectors;
                if (anchors[s] && anchors[next] && add(*anchors[s], *anchors[next], MetroRoadKind::Ring, true)) {
                    active[k][s] = anchors[s];
                    active[k][next] = anchors[next];
                }
            }
        }
        for (std::size_t k = 1; k < active.size(); ++k)
            for (int s = int(k); s < kSectors; s += 4) {
                const auto& a = active[k - 1][s], &b = active[k][(s + int(k)) % kSectors];
                if (a && b) add(*a, *b, MetroRoadKind::Highway, true);
            }

        std::vector<glm::dvec2> outer = metro.centres;
        for (const auto& ring : active)
            for (const auto& p : ring)
                if (p) outer.push_back(*p);

        // Arterials branch out from usable junctions and connect irregular flatter areas.
        // The sampling bins only space candidate sites. They never dictate which sites connect.
        std::vector<glm::dvec2> junctions = outer, sites;
        if (roadSite(land, metro.centre)) sites.push_back(metro.centre);
        const auto lo = layoutAt(metro.centre - metro.radius), hi = layoutAt(metro.centre + metro.radius);
        for (int z = lo.y; z <= hi.y; z += 2)
            for (int x = lo.x; x <= hi.x; x += 2) {
                Rng r(rng::hash(land.seed(), 0xA27E, metro.town, x, z));
                for (int k = 0; k < 4; ++k) {
                    const double dx = r.uniform(0.08f, 1.92f), dz = r.uniform(0.08f, 1.92f);
                    const glm::dvec2 p = (glm::dvec2(x, z) + glm::dvec2(dx, dz)) * kLayoutSize;
                    const auto* tile = out.tile(layoutAt(p));
                    if (!tile || tile->metro != i || !roadSite(land, p)) continue;
                    sites.push_back(p);
                    break;
                }
            }
        std::stable_sort(sites.begin(), sites.end(), [&](glm::dvec2 a, glm::dvec2 b) {
            return glm::distance(a, metro.centre) < glm::distance(b, metro.centre);
        });
        if (junctions.empty() && !sites.empty()) junctions.push_back(sites.front());
        for (const auto p : sites) {
            std::vector<std::pair<double, std::size_t>> nearby;
            for (std::size_t j = 0; j < junctions.size(); ++j) {
                const double distance = glm::distance(p, junctions[j]);
                if (distance < 8100.0) nearby.emplace_back(distance, j);
            }
            std::sort(nearby.begin(), nearby.end());
            if (nearby.empty() || nearby.front().first < 720.0) continue;
            for (std::size_t k = 0; k < std::min(std::size_t(5), nearby.size()); ++k)
                if (add(p, junctions[nearby[k].second], MetroRoadKind::Arterial, false)) {
                    junctions.push_back(p);
                    break;
                }
        }
    }
    return out;
}

}  // namespace town
