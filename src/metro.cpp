#include "metro.hpp"

#include "rng.hpp"
#include "terrain.hpp"
#include "towns.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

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

glm::dvec2 ringTowards(const Metro& metro, glm::dvec2 target) {
    glm::dvec2 best = ringPoint(metro, kRings.back(), 0);
    for (int i = 1; i < kSectors; ++i) {
        const auto p = ringPoint(metro, kRings.back(), i);
        if (glm::distance(p, target) < glm::distance(best, target)) best = p;
    }
    return best;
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
    if (r < 0.36) return District::InnerResidential;
    if (shore < 2600.0 || (r < 0.72 && std::cos(2.0 * a) > 0.91 && steep < 0.06))
        return District::Industrial;
    if ((r < 0.7 && steep > 0.055 && std::sin(a) < -0.35) || (shore < 4300.0 && std::cos(a) < -0.5))
        return District::Upscale;
    if (r < 0.8 && std::abs(std::sin(3.0 * a)) < 0.13) return District::Commercial;
    return District::Suburb;
}

bool dryRoute(const terrain::Island& land, glm::dvec2 a, glm::dvec2 b) {
    for (double t = 0.0; t <= 1.0; t += 0.125)
        if (land.shore(glm::mix(a, b, t)) < 25.0) return false;
    return true;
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

MetroLayout buildMetros(const terrain::Island& land, const std::vector<Town>& towns, grid::Bounds bounds) {
    MetroLayout out;
    for (std::size_t i = 0; i < towns.size(); ++i) {
        const Town& city = towns[i];
        if (!city.city || city.twin) continue;
        const double radius = std::clamp(1000.0 * std::sqrt(city.population / (2700.0 * kPi)), 3500.0, 38000.0);
        const glm::dvec2 centre = i == 0 && radius >= 16000.0
            ? land.mainCentre() + land.beachDir() * (land.mainlandRadius() * 0.28)
            : city.centre;
        out.metros_.push_back({int(i), city.population, centre, radius});
    }

    // Competing suburbs go to the nearer centre. Each city keeps its own core.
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
                if (steep > 0.21 && !downtown) continue;
                out.districts_.insert_or_assign(grid::pack(x, z),
                    DistrictTile{cell, i, downtown ? District::Downtown : landUse(d, metro.radius, shore, steep, phase)});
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
        const auto add = [&](glm::dvec2 a, glm::dvec2 b, MetroRoadKind kind) {
            if (!dryRoute(land, a, b)) return;
            const glm::ivec2 lo = layoutAt(glm::min(a, b)), hi = layoutAt(glm::max(a, b));
            const std::size_t id = out.roads_.size();
            out.roads_.push_back({a, b, kind, i});
            for (int z = lo.y; z <= hi.y; ++z)
                for (int x = lo.x; x <= hi.x; ++x) out.roadIndex_[grid::pack(x, z)].push_back(id);
        };
        const double phase = 0.17 * double(metro.town % 6);
        const int pitchCount = int(std::ceil(metro.radius / kArterialPitch));
        const auto node = [&](int x, int z) {
            Rng r(rng::hash(land.seed(), 0xA27E, metro.town, x, z));
            const double a = x * kArterialPitch + r.uniform(-90.0f, 90.0f);
            const double b = z * kArterialPitch + r.uniform(-90.0f, 90.0f);
            return metro.centre + direction(phase) * a + direction(phase + kPi * 0.5) * b;
        };
        for (int z = -pitchCount; z <= pitchCount; ++z)
            for (int x = -pitchCount; x <= pitchCount; ++x) {
                const glm::dvec2 a = node(x, z);
                for (const glm::dvec2 b : {node(x + 1, z), node(x, z + 1)}) {
                    const auto* tile = out.tile(layoutAt((a + b) * 0.5));
                    if (tile && tile->metro == i) add(a, b, MetroRoadKind::Arterial);
                }
            }

        const auto at = [&](double r, int sector) { return ringPoint(metro, r, sector); };
        const bool multiple = metro.radius > 9000.0;
        for (int sector = 0; sector < kSectors; ++sector) {
            for (std::size_t k = multiple ? 0 : kRings.size() - 1; k < kRings.size(); ++k)
                add(at(kRings[k], sector), at(kRings[k], sector + 1), MetroRoadKind::Ring);
            if (!multiple) continue;
            if (sector % 6 == 1) add(at(kRings[0], sector), at(kRings[1], sector + 1), MetroRoadKind::Highway);
            if (sector % 6 == 4) add(at(kRings[1], sector), at(kRings[2], sector + 2), MetroRoadKind::Highway);
        }
        // Connect to the nearest earlier city's ring where both ends can be reached over land.
        glm::dvec2 from, to;
        double best = 48000.0;
        for (std::size_t j = 0; j < i; ++j) {
            const auto& next = out.metros_[j];
            const glm::dvec2 a = ringTowards(metro, next.centre), b = ringTowards(next, metro.centre);
            const double distance = glm::distance(a, b);
            if (distance < best && dryRoute(land, a, b)) best = distance, from = a, to = b;
        }
        if (best < 48000.0) add(from, to, MetroRoadKind::Highway);
    }
    return out;
}

}  // namespace town
