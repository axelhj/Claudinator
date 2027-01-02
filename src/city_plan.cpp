#include "district_field.hpp"
#include "planning_batch.hpp"
#include "plan.hpp"
#include "city_gardens.hpp"

#include "rng.hpp"
#include "showcase_land.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace town {

float MetroPark::coverage(glm::dvec2 p) const {
    const glm::dvec2 offset = p - centre, across(-along.y, along.x);
    const glm::dvec2 q(glm::dot(offset, along) / radius.x, glm::dot(offset, across) / radius.y);
                                                                          
    const double waist = 0.90 + 0.15 * q.x * q.x + 0.09 * q.x;
    return float(1.0 - glm::smoothstep(0.82, 1.0, glm::length(glm::dvec2(q.x, q.y / waist))));
}

const MetroPark* Plan::metroPark(glm::ivec2 borough) const {
    const auto it = parksByBorough_.find(grid::pack(borough.x, borough.y));
    return it == parksByBorough_.end() ? nullptr : &parks_[it->second];
}

float Plan::parkCoverage(glm::dvec2 p) const {
    if (parks_.empty()) return 0.0f;
    const auto* park = metroPark(layoutAt(p));
    return park ? park->coverage(p) : 0.0f;
}

ParkAtlas Plan::parkAtlas() const {
    ParkAtlas atlas;
    if (metro_.metros().empty()) return atlas;
    constexpr int n = ParkAtlas::kSide;
    const auto& cities = metro_.metros();
    atlas.coverage.resize(cities.size() * n * n * 2);
    for (const Metro& city : cities) {
        const double half = city.radius + kLayoutSize;
        const glm::dvec2 origin = city.centre - half;
        atlas.bounds.emplace_back(float(origin.x), float(origin.y), float(0.5 / half), 0.0f);
    }
    for (const auto& [key, district] : metro_.districts()) {
        const glm::vec4 map = atlas.bounds[district.metro];
        const glm::dvec2 origin(map.x, map.y);
        const double pixelsPerMetre = double(map.z) * n;
        const glm::dvec2 first = glm::dvec2(district.cell) * kLayoutSize;
        const auto boundary = [&](glm::dvec2 p) {
            return glm::ivec2(glm::clamp(glm::ceil((p - origin) * pixelsPerMetre - 0.5), glm::dvec2(0), glm::dvec2(n)));
        };
        const glm::ivec2 lo = boundary(first), hi = boundary(first + kLayoutSize);
        const DistrictField field(metro_,district);
        for (int y=lo.y; y<hi.y; ++y) for (int x=lo.x; x<hi.x; ++x) {
            const auto p=origin+(glm::dvec2(x,y)+.5)/pixelsPerMetre;
            const auto i=(district.metro*n+std::size_t(y))*n+std::size_t(x);
            const float coverage=metro_.builtCoverage(p);
            if (coverage>0.f) atlas.coverage[2*i+1]=std::uint8_t(255.f*coverage*field.sample(p).intensity);
        }
    }
    for (const MetroPark& park : parks_) {
        const glm::vec4 map = atlas.bounds[park.metro];
        const glm::dvec2 origin(map.x, map.y);
        const double pitch = 1.0 / (double(map.z) * n);
        const double reach = std::max(park.radius.x, park.radius.y);
        const glm::ivec2 lo(glm::clamp(glm::floor((park.centre - reach - origin) / pitch), glm::dvec2(0), glm::dvec2(n - 1)));
        const glm::ivec2 hi(glm::clamp(glm::ceil((park.centre + reach - origin) / pitch), glm::dvec2(0), glm::dvec2(n - 1)));
        for (int y = lo.y; y <= hi.y; ++y)
            for (int x = lo.x; x <= hi.x; ++x) {
                const glm::dvec2 p = origin + (glm::dvec2(x, y) + 0.5) * pitch;
                auto& texel = atlas.coverage[2 * ((park.metro * n + std::size_t(y)) * n + std::size_t(x))];
                texel = std::max(texel, std::uint8_t(std::lround(255.0f * park.coverage(p))));
            }
    }
    return atlas;
}

void Plan::planMetroParks() {
    const auto add = [&](MetroPark park) {
        const auto tile = layoutAt(park.centre);
        parksByBorough_.emplace(grid::pack(tile.x, tile.y), parks_.size());
        parks_.push_back(std::move(park));
    };
    for (const auto& reach : island_.watershed().reaches()) {
        if (reach.kind != terrain::Watercourse::River || reach.from.halfWidth < 7.) continue;
        for (const double sign : {-1., 1.})
            if (auto park = riverGarden(*this, reach, sign)) add(std::move(*park));
    }
    for (std::size_t i = 0; i < metro_.metros().size(); ++i)
        if (auto park = centralGarden(*this, i)) add(std::move(*park));
    for (std::size_t i = 0; i < metro_.metros().size(); ++i) {
        const Metro& city = metro_.metros()[i];
        using Candidate = std::pair<std::uint64_t, std::uint64_t>;
        std::vector<Candidate> candidates;
        for (const auto& [key, tile] : metro_.districts()) {
            if (tile.metro != i || (tile.use != District::InnerResidential &&
                                   tile.use != District::Midtown && tile.use != District::Suburb)) continue;
            const double distance = glm::distance(layoutCentre(tile.cell), city.centre);
            if (distance < 1500.0 || distance > city.radius * 0.78) continue;
            candidates.emplace_back(rng::hash(seed(), 0x9A4B5, key), key);
        }
        std::sort(candidates.begin(), candidates.end());
        const std::size_t first = parks_.size();
        const int wanted = std::clamp(city.population / 640000 + 4, 5, 23);
        for (const auto& [rank, key] : candidates) {
            if (parks_.size() - first >= std::size_t(wanted)) break;
            const auto& tile = metro_.districts().at(key);
            Rng r(rank);
            const glm::dvec2 p = layoutCentre(tile.cell) + glm::dvec2(r.uniform(-96, 96), r.uniform(-96, 96));
            if (metroPark(tile.cell) || metro_.builtCoverage(p) < .25f) continue;
            const double spacing = std::clamp(city.radius * 0.125, 1780.0, 4600.0);
            if (std::any_of(parks_.begin() + std::ptrdiff_t(first), parks_.end(),
                            [&](const MetroPark& park) { return glm::distance(park.centre, p) < spacing; })) continue;
            const double spin = r.uniform(0.0f, float(2.0 * std::numbers::pi));
            const glm::dvec2 along(std::cos(spin), std::sin(spin)), across(-along.y, along.x);
            const glm::dvec2 radius(r.uniform(680, 890), r.uniform(380, 640));
            bool usable = true;
            for (const auto offset : {glm::dvec2(0), along * radius.x, -along * radius.x,
                                      across * radius.y, -across * radius.y}) {
                const auto q = p + offset;
                usable = usable && island_.shore(q) > 160.0 && slopeAt(island_, q) < 0.21 &&
                         !waterReserved(q, 9.0) && !onAirfield(q, 45.0) && !onHarbour(q, 35.0) && !nearRail(q, 15.0);
            }
            if (!usable) continue;
            parksByBorough_.emplace(key, parks_.size());
            parks_.push_back({p, along, radius, i});
        }
    }

    // Keep a generous apron between the mown rectangle and both the
    // axial walks and the innermost excursion of the loop trail.
    std::vector<std::optional<glm::dvec2>> pitches(parks_.size());
    planBatch<4,1>(parks_.size(),[&](std::size_t index) {
        const auto& park=parks_[index];
        if (park.radius.x < 390. || park.radius.y < 240. || !park.promenade.empty()) return;
        const glm::dvec2 side(-park.along.y, park.along.x);
        double best = 1.65;
        for (const double i : {-1., 1.}) for (const double j : {-1., 1.}) {
            const auto c = park.centre + park.along * (.22 * i * park.radius.x) + side * (.22 * j * park.radius.y);
            if (waterReserved(c, 36.) || nearRail(c, 40.) || island_.ground(c) < 6.) continue;
            double lo = 1e9, hi = -1e9;
            for (int x = -3; x <= 3 && hi-lo < best; ++x) for (int z = -2; z <= 2; ++z) {
                const double h = island_.ground(c + 9. * x * park.along + 8. * z * side);
                lo = std::min(lo, h);
                hi = std::max(hi, h);
            }
            if (hi - lo >= best) continue;
            bool clear = true;
            const auto roads = roadsNear(c - 66., c + 66.);
            for (const auto& ref : roads.roads)
                for (std::size_t k = 1; k < ref.road->pts.size(); ++k)
                    if (segmentDistance(c, ref.road->pts[k-1], ref.road->pts[k]) < ref.road->halfCorridor() + 34.)
                        clear = false;
            if (clear) { pitches[index] = c; best = hi - lo; }
        }
    });
    for (std::size_t i=0;i<parks_.size();++i) parks_[i].pitch=pitches[i];
}

namespace {

class DefaultCityPlan final : public CityPlan {
public:
    float density(District, grid::Zone, float base) const override { return base; }
    BuildingWeights buildings(District, grid::Zone, BuildingWeights base) const override { return base; }
    float adjacency(District a, District b) const override {
        if (a == b) return 1.0f;
        const auto pair = [=](District x, District y) {
            return (a == x && b == y) || (a == y && b == x);
        };
        if (pair(District::Rural, District::Downtown) || pair(District::Farmstead, District::Downtown)) return 0.0f;
        if (pair(District::Industrial, District::Upscale) ||
            pair(District::Rural, District::Midtown)) return 0.08f;
        return 0.75f;
    }
};

class ShowcaseCityPlan final : public CityPlan {
public:
    explicit ShowcaseCityPlan(Showcase showcase) : showcase_(showcase) {}
    float density(District, grid::Zone, float) const override {
        return showcase_ == Showcase::Dirt ? 0.5f : 1.0f;
    }
    BuildingWeights buildings(District, grid::Zone, BuildingWeights) const override {
        using gen::BuildingType;
        BuildingWeights weights{};
        if (showcase_ == Showcase::Dirt) weights.fill(1.0f);
        if (showcase_ == Showcase::Farms) {
            weights[std::size_t(BuildingType::Barn)] = 1.0f;
            weights[std::size_t(BuildingType::Victorian)] = 1.0f;
        }
        if (showcase_ == Showcase::Industry) {
            weights[std::size_t(BuildingType::Warehouse)] = 1.0f;
            weights[std::size_t(BuildingType::Loft)] = 1.0f;
        }
        return weights;
    }
    float adjacency(District a, District b) const override { return defaultCityPlan().adjacency(a, b); }

private:
    Showcase showcase_;
};

}              

Plan::Plan(const RegionFrame& frame, Showcase showcase)
    : cityPlan_(std::make_shared<ShowcaseCityPlan>(showcase)), showcase_(showcase),
      frame_(frame), island_(frame.terrainSeed, frame.coreBounds()) {
    island_.setGroundProfile([](std::uint64_t seed, glm::dvec2 p) {
        const double valley = 120.0 + 15.0 * std::sin(p.x / 550.0) + 13.0 * std::sin(p.y / 420.0);
        return glm::mix(valley, showcaseRelief(seed, p),
                        glm::smoothstep(950.0, 2800.0, glm::length(p)));
    });
    const auto addRoad = [&](Road road) {
        auto lo = road.pts.front(), hi = lo;
        for (const auto p : road.pts) lo = glm::min(lo, p), hi = glm::max(hi, p);
        roads_.lo = glm::min(roads_.lo, lo), roads_.hi = glm::max(roads_.hi, hi);
        roads_.bounds.push_back({lo, hi});
        roads_.roads.push_back(std::move(road));
    };
    if (showcase == Showcase::Highways) {
        island_.setGroundProfile(showcaseRelief);
        constexpr int side = 44;
        std::array<glm::dvec2, side * side> junctions;
        const auto junction = [&](int x, int z) {
            return junctions[std::size_t(z * side + x)];
        };
        for (int z = 0; z < side; ++z)
            for (int x = 0; x < side; ++x) {
                Rng r(rng::hash(seed(), 0x97, x, z));
                const auto p = (glm::dvec2(x, z) - (side - 1) * 0.5) * 125.0;
                junctions[std::size_t(z * side + x)] = p + glm::dvec2(
                    215.0 * std::sin(p.y / 640.0) + r.uniform(-55.0f, 55.0f),
                    250.0 * std::sin(p.x / 700.0) + r.uniform(-55.0f, 55.0f));
            }
        const auto highway = [&](glm::dvec2 a, glm::dvec2 b, std::uint64_t id) {
            const auto d = glm::normalize(b - a);
            const glm::dvec2 side(-d.y, d.x);
            Rng r(id);
            const double bend = r.uniform(0.08f, 0.13f) * glm::distance(a, b) * (r.chance(0.5f) ? 1.0 : -1.0);
            Road road{RoadKind::Highway, kHighwayWidth, 0.0, -1, false, {a}};
            for (int i = 1; i < 8; ++i) {
                const double t = i / 8.0;
                road.pts.push_back(glm::mix(a, b, t) + side * (bend * std::sin(3.141592653589793 * t)));
            }
            road.pts.push_back(b);
            road.layer = int(id % 8);
            addRoad(std::move(road));
        };
                                                                                              
        for (int z = 0; z < side; ++z)
            for (int x = 0; x < side; ++x) {
                const auto a = junction(x, z);
                for (int nz = z; nz <= std::min(z + 2, side - 1); ++nz)
                    for (int nx = std::max(x - 2, 0); nx <= std::min(x + 2, side - 1); ++nx) {
                        if (nz == z && nx <= x) continue;
                        const auto b = junction(nx, nz);
                        const auto mid = (a + b) * 0.5;
                        const double radius = glm::distance(a, mid);
                        if (radius < 17.0 || radius > 150.0) continue;
                        bool clear = true;
                        for (int j = std::max(z - 3, 0); clear && j <= std::min(nz + 3, side - 1); ++j)
                            for (int i = std::max(std::min(x, nx) - 3, 0); clear && i <= std::min(std::max(x, nx) + 3, side - 1); ++i)
                                if (glm::distance(junction(i, j), mid) < radius - 1e-6) clear = false;
                        if (clear) highway(a, b, rng::hash(seed(), x, z, nx, nz));
                    }
            }
        return;
    }
    if (showcase == Showcase::Airports) {
        island_.setGroundProfile(showcaseAirportGround);
        return;
    }
    const bool farms = showcase == Showcase::Farms, dirt = showcase == Showcase::Dirt;
    const auto zone = farms ? grid::Zone::Rural : grid::Zone::Industrial;
    hoods_.push_back({.zone = farms ? grid::Zone::Residential : zone, .reach = 1200.0});
    const double pitch = farms ? 76.0 : 44.0, depth = farms ? 32.0 : 42.0;
    std::array<glm::dvec2, 2> previousEnds{};
    for (int row = -5; row <= 5; ++row) {
        const double z = row * (farms ? 167.0 : 146.0);
        const double half = pitch * 10.5;
        const double width = dirt || farms ? 8.0 : 13.0;
        const double sidewalk = dirt || farms ? 0.0 : 2.5;
        Rng r(rng::hash(seed(), 0xC08, row));
        const double phase = r.uniform(-0.4f, 0.4f);
        const auto point = [=](double x) {
            return glm::dvec2(x, z + 50.0 * std::sin(x / 205.0 + phase) +
                                24.0 * std::sin(x / 106.0 + 0.15 * row));
        };
        Road road{RoadKind::Street, width, sidewalk, 0, false, {}};
        road.dirt = dirt || farms;
        for (int i = 0; i <= 63; ++i) road.pts.push_back(point(glm::mix(-half, half, i / 63.0)));
        const std::array ends{road.pts.front(), road.pts.back()};
        addRoad(std::move(road));
        if (row > -5) {
            const int end = grid::floorMod(row, 2);
            const auto a = previousEnds[std::size_t(end)], b = ends[std::size_t(end)];
            Road connector{RoadKind::Street, width, sidewalk, 0, false, {a}};
            connector.dirt = dirt || farms;
            connector.layer = 1;
            for (int i = 1; i < 12; ++i) {
                const double t = i / 12.0;
                connector.pts.push_back(glm::mix(a, b, t) + glm::dvec2(
                    (end == 0 ? -1.0 : 1.0) * 55.0 * std::sin(3.141592653589793 * t), 0.0));
            }
            connector.pts.push_back(b);
            addRoad(std::move(connector));
        }
        previousEnds = ends;
        for (int column = -10; column <= 10; ++column)
            for (const int side : {-1, 1}) {
                const double x = column * pitch;
                const auto tangent = glm::normalize(point(x + 1.0) - point(x - 1.0));
                const glm::dvec2 front = double(side) * glm::dvec2(tangent.y, -tangent.x);
                const auto centre = point(x) - front * (depth * 0.5 + width * 0.5 + sidewalk + 2.0);
                const auto cell = grid::cellAt(centre.x, centre.y);
                plotIndex_[grid::key(cell)].push_back(std::uint32_t(plots_.size()));
                plots_.push_back({.centre = centre, .front = front,
                                  .size = {farms ? 23.0 : 37.0, depth}, .zone = zone,
                                  .seed = rng::hash(seed(), 0xB17D, row, column, side), .verge=2.f});
            }
    }
}

std::vector<Airfield> Plan::showcaseAirfields(glm::dvec2 lo, glm::dvec2 hi) const {
    std::vector<Airfield> result;
    if (showcase_ != Showcase::Airports) return result;
    const glm::ivec2 first = glm::max(glm::ivec2(glm::floor(lo / kAirfieldPitch)), glm::ivec2(-kAirfieldHalfSites));
    const glm::ivec2 last = glm::min(glm::ivec2(glm::floor(hi / kAirfieldPitch)), glm::ivec2(kAirfieldHalfSites - 1));
    for (int z = first.y; z <= last.y; ++z)
        for (int x = first.x; x <= last.x; ++x) result.push_back(showcaseAirfield(seed(), {x, z}));
    return result;
}

const CityPlan& defaultCityPlan() {
    static const DefaultCityPlan plan;
    return plan;
}

float MetroLayout::builtCoverage(glm::dvec2 p) const {
    const auto* district = tile(layoutAt(p));
    if (!district) return 0;
    const auto& metro = metros_[district->metro];
    // Historical grids retain their aligned streets. Taper only where
    // undeveloped land cuts into the perimeter of the city.
    const float cover = metro.areas.empty() ? 1.f : urbanCoverage(seed_,metro.areas,p);
    if (cover <= 0) return 0;
    const auto cell = layoutAt(p);
    float fringe = 1.0f;
    for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) {
        const auto neighbour = cell + glm::ivec2(x, z);
        const auto* owner = tile(neighbour);
        if (owner && owner->metro == district->metro) continue;
        if (metro.areas.empty()) {
            const auto d=glm::max(glm::abs(p-layoutCentre(neighbour))-.5*kLayoutSize,0.);
            const double radius=640.+230.*noise::gradient(seed_,p/670.);
            fringe=std::min(fringe,float(glm::smoothstep(0.,radius,glm::length(d))));
            continue;
        }
        Rng random(rng::hash(seed_, 0xCA2FE, neighbour.x, neighbour.y));
        const glm::dvec2 offset(random.uniform(-.05f, .05f), random.uniform(-.05f, .05f));
        const auto centre = layoutCentre(neighbour) + offset * kLayoutSize;
        const double edge = glm::distance(p, centre) - kLayoutSize * random.uniform(.85f, .95f);
        fringe *= float(glm::smoothstep(0.0, 180.0, edge));
    }
    if (district->use == District::Downtown) {
        const auto local = glm::abs(p - layoutCentre(cell));
        const double edge = kLayoutSize * 0.5 - std::max(local.x, local.y);
        const double core = 1.0 - glm::smoothstep(0.16, 0.48, glm::distance(p, metro.centre) / kLayoutSize);
        fringe = glm::mix(fringe, 1.0f, float(core * glm::smoothstep(0.0, 180.0, edge)));
    }
    return cover * fringe;
}

void MetroLayout::append(MetroLayout other) {
    for (const auto& [key, district] : other.districts_)
        if (districts_.contains(key) || reserves_.contains(key)) return;
    if (metros_.empty()) seed_ = other.seed_;
    const auto metroOffset = metros_.size(), roadOffset = roads_.size();
    for (auto& metro : other.metros_) metros_.push_back(std::move(metro));
    for (auto& [key, district] : other.districts_) {
        district.metro += metroOffset;
        districts_.emplace(key, district);
    }
    for (const auto& [key, reserve] : other.reserves_)
        if (!districts_.contains(key)) reserves_.try_emplace(key, reserve);
    for (auto& road : other.roads_) {
        road.metro += metroOffset;
        roads_.push_back(road);
    }
    for (auto& [key, ids] : other.roadIndex_) {
        auto& existing = roadIndex_[key];
        for (const auto id : ids) existing.push_back(roadOffset + id);
    }
}

}                   
