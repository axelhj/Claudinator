#include "metro.hpp"

#include "airfields.hpp"
#include "metro_land.hpp"
#include "neighbourhood.hpp"
#include "noise.hpp"

#include "road_bends.hpp"
#include "roads.hpp"
#include "terrain.hpp"
#include "towns.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>
#include <optional>
#include <queue>
#include <tuple>
#include <unordered_set>

namespace town {
namespace {

constexpr double kPi = std::numbers::pi;
constexpr int kSectors = 24;
constexpr std::array<double, 4> kRings{0.24, 0.45, 0.65, 0.82};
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
    if (d < std::min(radius*.15, 1450.)) return District::Downtown;
    if (r < 0.52 && std::abs(std::sin(3.0 * a)) < 0.21) return District::Midtown;
    if (d < std::min(radius*.57, 4900.)) return District::InnerResidential;
    if (shore < 1500.0 || (r < 0.72 && std::cos(2.0 * a) > 0.94 && steep < 0.06))
        return District::Industrial;
    if ((r < 0.7 && steep > 0.055 && std::sin(a) < -0.35) || (shore < 4300.0 && std::cos(a) < -0.5))
        return District::Upscale;
    if (r < 0.76 && std::abs(std::sin(3.0 * a)) < 0.32) return District::Commercial;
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
        if (land.massif().reserves(p, 30.0) || land.reservesWater(p, 18.0) || landAt.shore < 60.0 || (i > 0 && std::abs(landAt.height - previous) > maxGrade * length / steps))
            return false;
        if (std::any_of(fields.begin(), fields.end(), [&](const Airfield& field) { return field.covers(p, 45.0); }))
            return false;
                                                                                 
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
    const auto turns=bends(length,r,kind==MetroRoadKind::Arterial ? kMetroBends : kTrunkBends);
    const int segments = std::clamp(int(std::ceil(length / 700.0)), 3, 32);
    const auto offsets = std::array{localBend, 0.0, -0.13, 0.13, -0.24, 0.24};
    for (std::size_t k = 0; k < (allowDetour ? offsets.size() : 2); ++k) {
        std::vector<glm::dvec2> points{a};
        const double bend = std::clamp(offsets[k] * length, -2200.0, 2200.0);
        const bool open=outerStreet(land,a) && outerStreet(land,b) && length>1800.;
        for (int i = 1; i <= segments; ++i) {
            const double t = double(i) / segments;
            // Add variation only to the initial survey. Keep the straight
            // and the wide obstacle detours as original fallback alignments.
            const double sweep=k==0 && open ? bendOffset(turns,length*t) : 0.;
            const glm::dvec2 p = glm::mix(a, b, t) + side * (4.0 * t * (1.0 - t) * bend+sweep);
            if (!buildable(land, points.back(), p, grade, fields)) break;
            points.push_back(p);
        }
        if (points.size() == std::size_t(segments + 1)) return points;
    }
    return {};
}

}              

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
    return t && builtCoverage(p) > .05f ? t->use : District::Rural;
}

MetroLayout buildMetros(const terrain::Island& land, const std::vector<Town>& towns, grid::Bounds bounds,
                         std::span<const Airfield> fields, int population, std::optional<glm::dvec2> centreHint) {
    MetroLayout out;
    out.seed_ = land.seed();
    if (towns.empty()) return out;
    const Town& city = towns.front();
    if (population == 0) population = city.population;
    const double footprint = population > city.population ? std::sqrt(2.0 / 3.0) : 1.0;
    const bool regionalCapital = centreHint && population >= 600000;
    const bool hub = regionalCapital && population>=900000;
    const double radius = hub ? 19700. : regionalCapital || population >= 3000000 ? 16200. : std::clamp(1000.0 * std::sqrt(population / (2450.0 * kPi)), 2400.0, 6500.0) * footprint;
    glm::dvec2 centre = centreHint.value_or(population >= 300000
        ? land.mainCentre() + land.beachDir() * (land.mainlandRadius() * 0.28)
        : city.centre);
    const auto coreSite = [&](glm::dvec2 p) {
        const auto dry = layoutCentre(layoutAt(p));
        if (land.massif().reserves(dry, kLayoutSize * 0.71) ||
            !bounds.contains(grid::cellAt(p.x, p.y)) || land.shore(dry) < 650.0 ||
            land.shore(p) < 650.0 || slopeAt(land, p) > 0.10 || land.height(p) > 240.0 ||
            std::any_of(fields.begin(), fields.end(), [&](const Airfield& a) { return a.covers(p, 650.0); }))
            return false;
        int clear = 0;
        for (int z = -1; z <= 1; ++z)
            for (int x = -1; x <= 1; ++x) {
                const auto q = dry + glm::dvec2(x, z) * 630.0;
                clear += land.shore(q) > 250.0 && slopeAt(land, q) < 0.12;
            }
        return clear >= 6;
    };
    if (!coreSite(centre)) {
        const auto start = layoutAt(centre);
        double best = 1e18;
        auto fit = city.centre;
                                                                                      
                                                                
        constexpr int reach = 20;
        for (int z = -reach; z <= reach; ++z)
            for (int x = -reach; x <= reach; ++x) {
                const auto p = layoutCentre(start + glm::ivec2(x, z));
                const double distance = glm::distance(centre, p);
                if (distance >= best || !coreSite(p)) continue;
                const double score = distance + 3.0 * land.height(p);
                if (score < best) best = score, fit = p;
            }
        if (centreHint && best >= 1e18) return out;
        centre = fit;
    }
    out.metros_.push_back({0, population, centre, radius, {centre}, urbanAreas(land.seed(), centre, radius)});

                                                                    
    for (std::size_t i = 0; i < out.metros_.size(); ++i) {
        const Metro& metro = out.metros_[i];
        const auto min = layoutAt(metro.centre - metro.radius * 1.08);
        const auto max = layoutAt(metro.centre + metro.radius * 1.08);
        const auto core = layoutAt(metro.centre);
        Rng r(rng::hash(land.seed(), 0x4E7A01, hub ? grid::pack(core.x,core.y) : metro.town));
        const double phase = r.uniform(0.0f, float(2.0 * kPi));
        const auto openSeed = rng::hash(land.seed(), 0x6E1B31, metro.town);
        for (int z = min.y; z <= max.y; ++z)
            for (int x = min.x; x <= max.x; ++x) {
                const glm::ivec2 cell(x, z);
                const glm::dvec2 p = layoutCentre(cell), d = p - metro.centre;
                const double distance = glm::length(d);
                const double fringe = 0.98 + 0.10 * std::sin(5.0 * std::atan2(d.y, d.x) + phase);
                if (land.massif().reserves(p, kLayoutSize * 0.71)) continue;
                const double shore = land.shore(p);
                if (shore < 600.0 || (cell != core && population > city.population && glm::length(p) < 9500.0) || distance > metro.radius * fringe + kLayoutSize * .71 || !bounds.contains(grid::cellAt(p.x, p.y))) continue;
                const auto* existing = out.tile(cell);
                const bool downtown = cell == core;
                if (existing && !downtown &&
                    (existing->use == District::Downtown || glm::distance(out.metros_[existing->metro].centre, p) < distance)) continue;
                const double steep = slope(land, p);
                if (!downtown && distance > metro.radius * 0.19) {
                    const auto reserve = reserveUse(land, metro, p, steep, phase);
                    if (reserve != ReserveUse::None) {
                        out.reserves_.try_emplace(grid::pack(x, z), reserve);
                        continue;
                    }
                }
                const auto use = downtown ? District::Downtown : landUse(d, metro.radius, shore, steep, phase);
                                                                              
                                                                               
                                                                                 
                if (use == District::Suburb && distance > metro.radius * 0.6) {
                    const double open = noise::fbm(openSeed, p / 6800.0, 2);
                    if (open + .30 * steep > .45) continue;
                }
                out.districts_.insert_or_assign(grid::pack(x, z), DistrictTile{cell, i, use});
            }
    }

    using Path = std::vector<glm::dvec2>;
    std::vector<Path> centreLinks;
    auto& metro = out.metros_.front();
    const auto primary = layoutAt(metro.centre);
    const auto tileKey = [](glm::ivec2 cell) { return grid::pack(cell.x, cell.y); };

                                                                                   
                                                                                    
    using Candidate = std::tuple<double, int, int>;
    std::priority_queue<Candidate, std::vector<Candidate>, std::greater<>> queue;
    queue.emplace(0.0, primary.x, primary.y);
    std::unordered_set<std::uint64_t> seen{tileKey(primary)}, connected;
    const std::size_t budget = std::min(out.districts_.size(), std::size_t(hub ? 208 : radius>9000. ? 168 : 48));
    while (!queue.empty() && connected.size() < budget) {
        const auto [score, x, z] = queue.top();
        queue.pop();
        const glm::ivec2 cell(x, z);
        connected.insert(tileKey(cell));
        for (const glm::ivec2 d : {glm::ivec2{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const auto next = cell + d;
            if (!out.tile(next) || !seen.insert(tileKey(next)).second) continue;
            const auto p = layoutCentre(next);
            const double cost = glm::distance(metro.centre, p) + 39000.0 * slope(land, p);
            queue.emplace(cost, next.x, next.y);
        }
    }
    std::erase_if(out.districts_, [&](const auto& entry) { return !connected.contains(entry.first); });

    const int wanted = hub ? 4 : std::clamp(population / 2300000 + 2, 2, 6);
    const double spacing = std::max(1750.0, .145 * radius);
    Rng shape(rng::hash(land.seed(), 0xC37E));
    const double startAngle = shape.uniform(0.0f, float(2.0 * kPi));
    for (int attempt = 0; attempt < 64 && int(metro.centres.size()) < wanted; ++attempt) {
        const double a = startAngle + 2.399963229728653 * attempt;
        const double distance = radius * shape.uniform(.23f, radius < 7000.0 ? .70f : .52f);
        const auto p = layoutCentre(layoutAt(centre + direction(a) * distance));
        if (!out.tile(layoutAt(p)) || out.builtCoverage(p) < .75f || !roadSite(land, p) ||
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

                                                                              
        using Ring = std::array<std::optional<glm::dvec2>, kSectors>;
        std::array<Ring, kRings.size()> active{};
        const bool multiple = metro.radius > 9000.0;
        for (std::size_t k = multiple ? 0 : 2; k < (multiple ? kRings.size() : 3); ++k) {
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

}                   
